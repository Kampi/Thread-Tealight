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

/** @brief Devicetree node of the voltage divider for the cell.
 */
#define BATTERY_NODE DT_NODELABEL(battery_sense)

/** @brief Devicetree node of the voltage divider for the charging pad.
 */
#define PAD_NODE DT_NODELABEL(pad_sense)

/** @brief Devicetree node with the GPIOs of the charger.
 */
#define CHARGER_NODE DT_PATH(zephyr_user)

namespace
{
/** @brief Time window to count the edges of the STAT output in milliseconds.
 */
constexpr uint32_t kStatusWindowMs = 3000;

/** @brief Number of edges in the window that are detected as fault. STAT blinks with 1 Hz then.
 */
constexpr atomic_val_t kStatusFaultEdges = 4;

/** @brief ADC channel of the cell voltage.
 */
const adc_dt_spec sBatteryChannel = ADC_DT_SPEC_GET(BATTERY_NODE);

/** @brief ADC channel of the pad voltage.
 */
const adc_dt_spec sPadChannel = ADC_DT_SPEC_GET(PAD_NODE);

/** @brief Output that connects the voltage divider to the cell.
 */
const gpio_dt_spec sBatteryEnable = GPIO_DT_SPEC_GET(BATTERY_NODE, power_gpios);

/** @brief STAT output of the charger, active while the cell is charged.
 */
const gpio_dt_spec sChargeStatus = GPIO_DT_SPEC_GET(CHARGER_NODE, charge_status_gpios);

/** @brief Output that stops the charger.
 */
const gpio_dt_spec sChargeDisable = GPIO_DT_SPEC_GET(CHARGER_NODE, charge_disable_gpios);

/** @brief Point of the discharge curve.
 */
struct Point {
    int32_t voltage; /**< Cell voltage in mV */
    int32_t percent; /**< State of charge */
};

/** @brief Discharge curve of a NiMH cell with a small load. It is flat, so the result is only an estimation.
 */
constexpr std::array<Point, 7> kDischargeCurve = { {
    { 1000, 0 },
    { 1100, 5 },
    { 1180, 20 },
    { 1220, 40 },
    { 1250, 60 },
    { 1290, 80 },
    { 1350, 100 },
} };

/** @brief Called after each measurement.
 */
Battery::Callback sCallback;

/** @brief Last battery status.
 */
Battery::Status sStatus;

/** @brief The state of charge was estimated at least once.
 */
bool sHasPercent;

/** @brief The firmware stopped the charger because of a high cell voltage, until the tealight leaves the pad.
 */
bool sChargerStopped;

/** @brief The charger reports a fault.
 */
bool sFault;

/** @brief Edges of the STAT output in the current window.
 */
atomic_t sEdges;

/** @brief GPIO callback of the STAT output.
 */
gpio_callback sStatusCallback;

void StartHandler(k_work *work);
void MeasureHandler(k_work *work);
void StatusHandler(k_work *work);

/** @brief Starts a measurement.
 */
K_WORK_DELAYABLE_DEFINE(sStartWork, StartHandler);

/** @brief Measures after the voltage divider has settled.
 */
K_WORK_DELAYABLE_DEFINE(sMeasureWork, MeasureHandler);

/** @brief Evaluates the edges of the STAT output at the end of the window.
 */
K_WORK_DELAYABLE_DEFINE(sStatusWork, StatusHandler);

/** @brief         Estimate the state of charge with the discharge curve.
 *  @param voltage Cell voltage in mV
 *  @return        State of charge from 0 to 100
 */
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

/** @brief            Measure the input voltage of a voltage divider.
 *  @param channel    ADC channel
 *  @param fullOhms   Resistance of the whole divider
 *  @param outputOhms Resistance of the measured part
 *  @param voltage    Input voltage in mV, only valid without an error
 *  @return           0 when successful
 */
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

/** @brief Stop the charger if the cell voltage is too high and update the charge state.
 */
void UpdateCharger()
{
    if (sStatus.onPad == false) {
        /* Allow the next charge cycle */
        sChargerStopped = false;
        sFault = false;
    } else if ((sChargerStopped == false) && (sStatus.voltage > CONFIG_TEALIGHT_BATTERY_CHARGE_LIMIT_MV)) {
        LOG_ERR("Cell voltage is too high, charger stopped");
        sChargerStopped = true;
    }

    gpio_pin_set_dt(&sChargeDisable, sChargerStopped);

    if (sStatus.onPad == false) {
        sStatus.charge = Battery::Charge::NotCharging;
    } else if (sChargerStopped || sFault) {
        sStatus.charge = Battery::Charge::Fault;
    } else if (gpio_pin_get_dt(&sChargeStatus) > 0) {
        sStatus.charge = Battery::Charge::Charging;
    } else {
        sStatus.charge = Battery::Charge::Full;
    }
}

/** @brief Update the state of charge and detect an empty cell.
 */
void UpdatePercent()
{
    /* The voltage is too high for the curve while the cell is charged: keep the last value */
    if (sStatus.charge == Battery::Charge::Full) {
        sStatus.percent = 100;
    } else if ((sStatus.charge == Battery::Charge::NotCharging) || (sHasPercent == false)) {
        sStatus.percent = GetPercent(sStatus.voltage);
    }
    sHasPercent = true;

    if (sStatus.onPad || (sStatus.voltage >= CONFIG_TEALIGHT_BATTERY_RECOVERED_MV)) {
        sStatus.empty = false;
    } else if (sStatus.voltage < CONFIG_TEALIGHT_BATTERY_EMPTY_MV) {
        sStatus.empty = true;
    }
}

/** @brief      Enable the voltage divider and schedule the measurement.
 *  @param work Unused
 */
void StartHandler(k_work *work)
{
    gpio_pin_set_dt(&sBatteryEnable, 1);
    k_work_reschedule(&sMeasureWork, K_USEC(DT_PROP(BATTERY_NODE, power_on_sample_delay_us)));
}

/** @brief      Measure the cell and the pad, report the status and schedule the next measurement.
 *  @param work Unused
 */
void MeasureHandler(k_work *work)
{
    int32_t battery = 0;
    int32_t pad = 0;

    int error = Read(sBatteryChannel, DT_PROP(BATTERY_NODE, full_ohms), DT_PROP(BATTERY_NODE, output_ohms), battery);
    gpio_pin_set_dt(&sBatteryEnable, 0);

    if (error == 0) {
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

/** @brief      Detect a fault of the charger and start a new measurement.
 *  @param work Unused
 */
void StatusHandler(k_work *work)
{
    sFault = atomic_set(&sEdges, 0) >= kStatusFaultEdges;
    k_work_reschedule(&sStartWork, K_NO_WAIT);
}

/** @brief          Interrupt of the STAT output, counts the edges.
 *  @param port     Unused
 *  @param callback Unused
 *  @param pins     Unused
 */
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

    if ((adc_is_ready_dt(&sBatteryChannel) == false) || (gpio_is_ready_dt(&sBatteryEnable) == false) ||
        (gpio_is_ready_dt(&sChargeStatus) == false) || (gpio_is_ready_dt(&sChargeDisable) == false)) {
        return -ENODEV;
    }

    int error = gpio_pin_configure_dt(&sBatteryEnable, GPIO_OUTPUT_INACTIVE);
    if (error == 0) {
        error = gpio_pin_configure_dt(&sChargeDisable, GPIO_OUTPUT_INACTIVE);
    }
    if (error == 0) {
        error = gpio_pin_configure_dt(&sChargeStatus, GPIO_INPUT);
    }
    if (error == 0) {
        error = adc_channel_setup_dt(&sBatteryChannel);
    }
    if (error == 0) {
        error = adc_channel_setup_dt(&sPadChannel);
    }
    if (error == 0) {
        gpio_init_callback(&sStatusCallback, OnStatusEdge, BIT(sChargeStatus.pin));
        error = gpio_add_callback_dt(&sChargeStatus, &sStatusCallback);
    }
    if (error == 0) {
        error = gpio_pin_interrupt_configure_dt(&sChargeStatus, GPIO_INT_EDGE_BOTH);
    }
    if (error) {
        return error;
    }

    k_work_schedule(&sStartWork, K_NO_WAIT);

    return 0;
}
} // namespace Battery
