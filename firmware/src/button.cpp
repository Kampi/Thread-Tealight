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

#include "button.h"

#include <zephyr/drivers/gpio.h>
#include <zephyr/kernel.h>

namespace
{
constexpr k_timeout_t kDebounce = K_MSEC(25);
constexpr k_timeout_t kDoubleClick = K_MSEC(350);
constexpr int64_t kPairingHoldMs = 3000;
constexpr int64_t kResetWarningMs = 7000;
constexpr int64_t kResetMs = 10000;

enum class Hold : uint8_t { Released, Pressed, Warning, Done };

const gpio_dt_spec sButton = GPIO_DT_SPEC_GET(DT_ALIAS(sw0), gpios);

Button::Callback sCallback;
gpio_callback sGpioCallback;
Hold sHold = Hold::Released;
int64_t sPressTime;
bool sClickPending;

void DebounceHandler(k_work *work);
void HoldHandler(k_work *work);
void ClickHandler(k_work *work);
K_WORK_DELAYABLE_DEFINE(sDebounceWork, DebounceHandler);
K_WORK_DELAYABLE_DEFINE(sHoldWork, HoldHandler);
K_WORK_DELAYABLE_DEFINE(sClickWork, ClickHandler);

void OnPress()
{
    sHold = Hold::Pressed;
    sPressTime = k_uptime_get();
    k_work_reschedule(&sHoldWork, K_MSEC(kResetWarningMs));
}

void OnRelease()
{
    const Hold hold = sHold;
    const int64_t duration = k_uptime_get() - sPressTime;

    sHold = Hold::Released;
    k_work_cancel_delayable(&sHoldWork);

    if (hold == Hold::Done) {
        return;
    }

    if (hold == Hold::Warning) {
        sCallback(Button::Event::ResetCancel);
    } else if (duration >= kPairingHoldMs) {
        sCallback(Button::Event::PairingHold);
    } else if (sClickPending) {
        sClickPending = false;
        k_work_cancel_delayable(&sClickWork);
        sCallback(Button::Event::DoubleClick);
    } else {
        sClickPending = true;
        k_work_reschedule(&sClickWork, kDoubleClick);
    }
}

void DebounceHandler(k_work *work)
{
    const bool pressed = gpio_pin_get_dt(&sButton) > 0;

    if (pressed && (sHold == Hold::Released)) {
        OnPress();
    } else if (!pressed && (sHold != Hold::Released)) {
        OnRelease();
    }
}

void HoldHandler(k_work *work)
{
    if (sHold == Hold::Pressed) {
        sHold = Hold::Warning;
        k_work_reschedule(&sHoldWork, K_MSEC(kResetMs - kResetWarningMs));
        sCallback(Button::Event::ResetWarning);
    } else if (sHold == Hold::Warning) {
        sHold = Hold::Done;
        sCallback(Button::Event::Reset);
    }
}

void ClickHandler(k_work *work)
{
    if (sClickPending) {
        sClickPending = false;
        sCallback(Button::Event::Click);
    }
}

void OnEdge(const device *port, gpio_callback *callback, gpio_port_pins_t pins)
{
    k_work_reschedule(&sDebounceWork, kDebounce);
}
} // namespace

namespace Button
{
int Init(Callback callback)
{
    sCallback = callback;

    if (!gpio_is_ready_dt(&sButton)) {
        return -ENODEV;
    }

    int error = gpio_pin_configure_dt(&sButton, GPIO_INPUT);
    if (error) {
        return error;
    }

    gpio_init_callback(&sGpioCallback, OnEdge, BIT(sButton.pin));
    error = gpio_add_callback_dt(&sButton, &sGpioCallback);
    if (error) {
        return error;
    }

    return gpio_pin_interrupt_configure_dt(&sButton, GPIO_INT_EDGE_BOTH);
}
} // namespace Button
