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

#include "light.h"

#include <algorithm>
#include <array>
#include <cstdlib>

#include <zephyr/drivers/pwm.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/random/random.h>
#include <zephyr/sys/atomic.h>

LOG_MODULE_DECLARE(app, CONFIG_CHIP_APP_LOG_LEVEL);

namespace
{
constexpr uint32_t kTickMs = 25;

/** Brightness with 16 bit resolution, as seen by the eye */
constexpr int32_t kBrightnessMax = 65535;

/** Brightness of the lowest level: a duty cycle of 0.5 %, otherwise the LED looks like it is off */
constexpr int32_t kBrightnessMin = 4634;

/** Brightness levels of the indications */
constexpr int32_t kPairingMax = kBrightnessMax / 4;
constexpr int32_t kBatteryEmptyMax = kBrightnessMax / 5;
constexpr int32_t kBlinkMax = kBrightnessMax / 2;

constexpr uint32_t kBreathingTicks = 3000 / kTickMs;
constexpr uint32_t kIdentifyTicks = 1000 / kTickMs;
constexpr uint32_t kResetTicks = 200 / kTickMs;
constexpr uint32_t kBatteryEmptyTicks = 300 / kTickMs;
constexpr uint32_t kBatteryEmptyFlashes = 3;

constexpr uint8_t kLevelMax = 254;

const pwm_dt_spec sChannels[] = {
    PWM_DT_SPEC_GET(DT_ALIAS(led_r)),
    PWM_DT_SPEC_GET(DT_ALIAS(led_g)),
    PWM_DT_SPEC_GET(DT_ALIAS(led_b)),
};

/** Share of each channel in percent. The RGB LED is mixed to the color of a candle */
#ifdef CONFIG_TEALIGHT_RGB_LED
constexpr std::array<uint32_t, 3> kChannelScale = { 100, 32, 3 };
#else
constexpr std::array<uint32_t, 3> kChannelScale = { 100, 100, 100 };
#endif

/** One flickering flame. The factor is the brightness in permille */
struct Flame {
    int32_t factor = 1000;
    int32_t target = 1000;
    uint32_t ticks = 0;
};

/* Requested state, written by all threads */
atomic_t sOn;
atomic_t sCandle;
atomic_t sBlocked;
atomic_t sLevel = ATOMIC_INIT(kLevelMax);
atomic_t sIndication;

/* State of the work queue */
std::array<Flame, 3> sFlames;
std::array<uint32_t, 3> sPulses;
int32_t sBrightness;
uint32_t sIndicationTick;
Light::Indication sLastIndication = Light::Indication::None;

void UpdateHandler(k_work *work);
K_WORK_DELAYABLE_DEFINE(sUpdateWork, UpdateHandler);

uint32_t Random(uint32_t min, uint32_t max)
{
    return min + (sys_rand32_get() % (max - min + 1));
}

void UpdateFlame(Flame &flame)
{
    if (flame.ticks == 0) {
        /* Mostly a calm flame, sometimes a draft */
        if (Random(0, 99) < 8) {
            flame.target = Random(350, 600);
            flame.ticks = Random(2, 5);
        } else {
            flame.target = Random(700, 1000);
            flame.ticks = Random(3, 14);
        }
    }

    flame.ticks--;
    flame.factor += (flame.target - flame.factor) / 3;
}

void Write(size_t channel, int32_t brightness)
{
    /* The eye has a nonlinear sensitivity: square the brightness to get the duty cycle */
    const uint64_t duty = (static_cast<uint64_t>(brightness) * brightness) / kBrightnessMax;
    const uint32_t pulse = static_cast<uint32_t>((sChannels[channel].period * duty * kChannelScale[channel]) /
                                                 (100ULL * kBrightnessMax));

    if (pulse == sPulses[channel]) {
        return;
    }

    const int error = pwm_set_pulse_dt(&sChannels[channel], pulse);
    if (error) {
        LOG_ERR("Cannot set LED channel %u: %d", channel, error);
        return;
    }

    sPulses[channel] = pulse;
}

void WriteAll(int32_t brightness)
{
    for (size_t i = 0; i < ARRAY_SIZE(sChannels); i++) {
        Write(i, brightness);
    }
}

/* Returns false when the indication is finished */
bool UpdateIndication(Light::Indication indication)
{
    const uint32_t tick = sIndicationTick++;

    switch (indication) {
        case Light::Indication::Pairing: {
            const int32_t position = tick % kBreathingTicks;
            const int32_t half = kBreathingTicks / 2;

            WriteAll((kPairingMax * ((position < half) ? position : (2 * half - position))) / half);
            return true;
        }
        case Light::Indication::Identify:
            WriteAll(((tick % kIdentifyTicks) < (kIdentifyTicks / 2)) ? kBlinkMax : 0);
            return true;
        case Light::Indication::Reset:
            WriteAll(((tick % kResetTicks) < (kResetTicks / 2)) ? kBlinkMax : 0);
            return true;
        case Light::Indication::BatteryEmpty:
            WriteAll(((tick % kBatteryEmptyTicks) < (kBatteryEmptyTicks / 3)) ? kBatteryEmptyMax : 0);
            return tick < (kBatteryEmptyFlashes * kBatteryEmptyTicks);
        default:
            return false;
    }
}

/* Returns false when the LED doesn't change any more */
bool UpdateLight(bool on)
{
    const int32_t level = atomic_get(&sLevel);
    const int32_t target = on ? kBrightnessMin + ((level - 1) * (kBrightnessMax - kBrightnessMin)) / (kLevelMax - 1) : 0;
    const int32_t difference = target - sBrightness;

    /* Fade to the new brightness */
    if (std::abs(difference) < 512) {
        sBrightness = target;
    } else {
        sBrightness += difference / 6;
    }

    if ((sBrightness == 0) || !atomic_get(&sCandle)) {
        WriteAll(sBrightness);
        return sBrightness != target;
    }

    for (size_t i = 0; i < ARRAY_SIZE(sChannels); i++) {
        UpdateFlame(sFlames[i]);

        /* The channels of the RGB LED need the same factor, otherwise the color changes */
        const Flame &flame = IS_ENABLED(CONFIG_TEALIGHT_RGB_LED) ? sFlames[0] : sFlames[i];
        Write(i, (static_cast<int64_t>(sBrightness) * flame.factor) / 1000);
    }

    return true;
}

void UpdateHandler(k_work *work)
{
    const bool on = atomic_get(&sOn) && !atomic_get(&sBlocked);
    const auto requested = static_cast<Light::Indication>(atomic_get(&sIndication));
    Light::Indication indication = requested;

    if ((indication == Light::Indication::Pairing) && (on || (sBrightness != 0))) {
        indication = Light::Indication::None;
    }

    if (indication != sLastIndication) {
        sLastIndication = indication;
        sIndicationTick = 0;
    }

    bool active;
    if (indication != Light::Indication::None) {
        active = UpdateIndication(indication);
        if (!active) {
            /* Keep an indication that was requested in the meantime */
            atomic_cas(&sIndication, static_cast<atomic_val_t>(requested),
                       static_cast<atomic_val_t>(Light::Indication::None));
            active = true;
        }
    } else {
        active = UpdateLight(on) || (requested != Light::Indication::None);
    }

    if (active) {
        k_work_schedule(&sUpdateWork, K_MSEC(kTickMs));
    }
}

void Update()
{
    k_work_reschedule(&sUpdateWork, K_NO_WAIT);
}
}

namespace Light
{
int Init()
{
    for (const pwm_dt_spec &channel : sChannels) {
        if (!pwm_is_ready_dt(&channel)) {
            LOG_ERR("PWM is not ready");
            return -ENODEV;
        }

        const int error = pwm_set_pulse_dt(&channel, 0);
        if (error) {
            return error;
        }
    }

    return 0;
}

void SetOn(bool on)
{
    atomic_set(&sOn, on);
    Update();
}

void SetLevel(uint8_t level)
{
    atomic_set(&sLevel, std::clamp<uint8_t>(level, 1, kLevelMax));
    Update();
}

void SetCandle(bool enable)
{
    atomic_set(&sCandle, enable);
    Update();
}

void SetBlocked(bool block)
{
    atomic_set(&sBlocked, block);
    Update();
}

void SetIndication(Indication indication)
{
    atomic_set(&sIndication, static_cast<atomic_val_t>(indication));
    Update();
}
}
