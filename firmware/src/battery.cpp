/*
 * This file is part of the Thread-Tealight project <https://github.com/Kampi/Thread-Tealight>.
 * Copyright (c) 2027 Daniel Kampert.
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, version 3.
 *
 * This program is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU
 * General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <http://www.gnu.org/licenses/>.
 */

#include "battery.h"

#include <algorithm>
#include <array>

#include <zephyr/drivers/adc.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/atomic.h>

LOG_MODULE_DECLARE(app, CONFIG_CHIP_APP_LOG_LEVEL);

#define BATTERY_NODE DT_NODELABEL(battery_sense)
#define PAD_NODE DT_NODELABEL(pad_sense)
#define CHARGER_NODE DT_PATH(zephyr_user)

namespace
{
/** The STAT output blinks with 1 Hz in case of a fault */
constexpr uint32_t kStatusWindowMs = 3000;
constexpr atomic_val_t kStatusFaultEdges = 4;

const adc_dt_spec sBatteryChannel = ADC_DT_SPEC_GET(BATTERY_NODE);
const adc_dt_spec sPadChannel = ADC_DT_SPEC_GET(PAD_NODE);
const gpio_dt_spec sBatteryEnable = GPIO_DT_SPEC_GET(BATTERY_NODE, power_gpios);
const gpio_dt_spec sChargeStatus = GPIO_DT_SPEC_GET(CHARGER_NODE, charge_status_gpios);
const gpio_dt_spec sChargeDisable = GPIO_DT_SPEC_GET(CHARGER_NODE, charge_disable_gpios);

struct Point {
    int32_t voltage;
    int32_t percent;
};

/** Discharge curve of a NiMH cell with a small load. It is flat, so the result is only an estimation */
constexpr std::array<Point, 7> kDischargeCurve = { {
    { 1000, 0 },
    { 1100, 5 },
    { 1180, 20 },
    { 1220, 40 },
    { 1250, 60 },
    { 1290, 80 },
    { 1350, 100 },
} };

Battery::Callback sCallback;
Battery::Status sStatus;
bool sHasPercent;
bool sChargerStopped;
bool sFault;
atomic_t sEdges;
gpio_callback sStatusCallback;

void StartHandler(k_work *work);
void MeasureHandler(k_work *work);
void StatusHandler(k_work *work);
K_WORK_DELAYABLE_DEFINE(sStartWork, StartHandler);
K_WORK_DELAYABLE_DEFINE(sMeasureWork, MeasureHandler);
K_WORK_DELAYABLE_DEFINE(sStatusWork, StatusHandler);

uint8_t GetPercent(int32_t voltage)
{
    if (voltage <= kDischargeCurve.front().voltage) {
        return 0;
    }

    for (size_t i = 1; i < kDischargeCurve.size(); i++) {
        const Point &low = kDischargeCurve[i - 1];
        const Point &high = kDischargeCurve[i];

        if (voltage < high.voltage) {
            return low.percent +
                   ((voltage - low.voltage) * (high.percent - low.percent)) / (high.voltage - low.voltage);
        }
    }

    return 100;
}

int Read(const adc_dt_spec &channel, uint32_t fullOhms, uint32_t outputOhms, int32_t &voltage)
{
    int16_t raw = 0;
    adc_sequence sequence = {};

    sequence.buffer = &raw;
    sequence.buffer_size = sizeof(raw);

    int error = adc_sequence_init_dt(&channel, &sequence);
    if (error) {
        return error;
    }

    error = adc_read_dt(&channel, &sequence);
    if (error) {
        return error;
    }

    int32_t value = std::max<int32_t>(raw, 0);
    error = adc_raw_to_millivolts_dt(&channel, &value);
    if (error) {
        return error;
    }

    voltage = (static_cast<int64_t>(value) * fullOhms) / outputOhms;

    return 0;
}

void UpdateCharger()
{
    if (!sStatus.onPad) {
        /* Allow the next charge cycle */
        sChargerStopped = false;
        sFault = false;
    } else if (!sChargerStopped && (sStatus.voltage > CONFIG_TEALIGHT_BATTERY_CHARGE_LIMIT_MV)) {
        LOG_ERR("Cell voltage is too high, charger stopped");
        sChargerStopped = true;
    }

    gpio_pin_set_dt(&sChargeDisable, sChargerStopped);

    if (!sStatus.onPad) {
        sStatus.charge = Battery::Charge::NotCharging;
    } else if (sChargerStopped || sFault) {
        sStatus.charge = Battery::Charge::Fault;
    } else if (gpio_pin_get_dt(&sChargeStatus) > 0) {
        sStatus.charge = Battery::Charge::Charging;
    } else {
        sStatus.charge = Battery::Charge::Full;
    }
}

void UpdatePercent()
{
    /* The voltage is too high for the curve while the cell is charged: keep the last value */
    if (sStatus.charge == Battery::Charge::Full) {
        sStatus.percent = 100;
    } else if ((sStatus.charge == Battery::Charge::NotCharging) || !sHasPercent) {
        sStatus.percent = GetPercent(sStatus.voltage);
    }
    sHasPercent = true;

    if (sStatus.onPad || (sStatus.voltage >= CONFIG_TEALIGHT_BATTERY_RECOVERED_MV)) {
        sStatus.empty = false;
    } else if (sStatus.voltage < CONFIG_TEALIGHT_BATTERY_EMPTY_MV) {
        sStatus.empty = true;
    }
}

void StartHandler(k_work *work)
{
    gpio_pin_set_dt(&sBatteryEnable, 1);
    k_work_reschedule(&sMeasureWork, K_USEC(DT_PROP(BATTERY_NODE, power_on_sample_delay_us)));
}

void MeasureHandler(k_work *work)
{
    int32_t battery = 0;
    int32_t pad = 0;

    int error = Read(sBatteryChannel, DT_PROP(BATTERY_NODE, full_ohms), DT_PROP(BATTERY_NODE, output_ohms), battery);
    gpio_pin_set_dt(&sBatteryEnable, 0);

    if (!error) {
        error = Read(sPadChannel, DT_PROP(PAD_NODE, full_ohms), DT_PROP(PAD_NODE, output_ohms), pad);
    }

    if (error) {
        LOG_ERR("Battery measurement failed: %d", error);
    } else {
        sStatus.voltage = battery;
        sStatus.onPad = pad > CONFIG_TEALIGHT_PAD_PRESENT_MV;

        UpdateCharger();
        UpdatePercent();

        LOG_INF("Cell %d mV (%u %%), pad %d mV, charge state %u", battery, sStatus.percent, pad,
                static_cast<unsigned int>(sStatus.charge));

        sCallback(sStatus);
    }

    k_work_schedule(&sStartWork, K_SECONDS(sStatus.onPad ? CONFIG_TEALIGHT_BATTERY_PAD_INTERVAL_S :
                                                           CONFIG_TEALIGHT_BATTERY_INTERVAL_S));
}

void StatusHandler(k_work *work)
{
    sFault = atomic_set(&sEdges, 0) >= kStatusFaultEdges;
    k_work_reschedule(&sStartWork, K_NO_WAIT);
}

void OnStatusEdge(const device *port, gpio_callback *callback, gpio_port_pins_t pins)
{
    atomic_inc(&sEdges);

    /* Counts all edges in the window, because a pending work isn't moved */
    k_work_schedule(&sStatusWork, K_MSEC(kStatusWindowMs));
}
} // namespace

namespace Battery
{
int Init(Callback callback)
{
    sCallback = callback;

    if (!adc_is_ready_dt(&sBatteryChannel) || !gpio_is_ready_dt(&sBatteryEnable) || !gpio_is_ready_dt(&sChargeStatus) ||
        !gpio_is_ready_dt(&sChargeDisable)) {
        return -ENODEV;
    }

    int error = gpio_pin_configure_dt(&sBatteryEnable, GPIO_OUTPUT_INACTIVE);
    if (!error) {
        error = gpio_pin_configure_dt(&sChargeDisable, GPIO_OUTPUT_INACTIVE);
    }
    if (!error) {
        error = gpio_pin_configure_dt(&sChargeStatus, GPIO_INPUT);
    }
    if (!error) {
        error = adc_channel_setup_dt(&sBatteryChannel);
    }
    if (!error) {
        error = adc_channel_setup_dt(&sPadChannel);
    }
    if (!error) {
        gpio_init_callback(&sStatusCallback, OnStatusEdge, BIT(sChargeStatus.pin));
        error = gpio_add_callback_dt(&sChargeStatus, &sStatusCallback);
    }
    if (!error) {
        error = gpio_pin_interrupt_configure_dt(&sChargeStatus, GPIO_INT_EDGE_BOTH);
    }
    if (error) {
        return error;
    }

    k_work_schedule(&sStartWork, K_NO_WAIT);

    return 0;
}
} // namespace Battery
