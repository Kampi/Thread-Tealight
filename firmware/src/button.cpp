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
/** @brief Time without an edge until the button is read.
 */
constexpr k_timeout_t kDebounce = K_MSEC(25);

/** @brief Maximum time between two short presses.
 */
constexpr k_timeout_t kDoubleClick = K_MSEC(350);

/** @brief Minimum time of a press for the pairing mode in milliseconds.
 */
constexpr int64_t kPairingHoldMs = 3000;

/** @brief Time of a press until the warning of the factory reset in milliseconds.
 */
constexpr int64_t kResetWarningMs = 7000;

/** @brief Time of a press until the factory reset in milliseconds.
 */
constexpr int64_t kResetMs = 10000;

/** @brief State of a press.
 */
enum class Hold : uint8_t {
    Released, /**< The button is not pressed */
    Pressed, /**< The button is pressed */
    Warning, /**< The warning of the factory reset was reported */
    Done, /**< The factory reset was reported */
};

/** @brief Input of the button.
 */
const gpio_dt_spec sButton = GPIO_DT_SPEC_GET(DT_ALIAS(sw0), gpios);

/** @brief Called for each event.
 */
Button::Callback sCallback;

/** @brief GPIO callback of the button.
 */
gpio_callback sGpioCallback;

/** @brief State of the current press.
 */
Hold sHold = Hold::Released;

/** @brief Start of the current press, uptime in milliseconds.
 */
int64_t sPressTime;

/** @brief A short press waits for a possible second one.
 */
bool sClickPending;

void DebounceHandler(k_work *work);
void HoldHandler(k_work *work);
void ClickHandler(k_work *work);

/** @brief Reads the button after the debounce time.
 */
K_WORK_DELAYABLE_DEFINE(sDebounceWork, DebounceHandler);

/** @brief Handles a long press.
 */
K_WORK_DELAYABLE_DEFINE(sHoldWork, HoldHandler);

/** @brief Reports a short press if no second one follows.
 */
K_WORK_DELAYABLE_DEFINE(sClickWork, ClickHandler);

/** @brief Handle the start of a press.
 */
void OnPress()
{
    sHold = Hold::Pressed;
    sPressTime = k_uptime_get();
    k_work_reschedule(&sHoldWork, K_MSEC(kResetWarningMs));
}

/** @brief Handle the end of a press and report the event that belongs to its duration.
 */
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

/** @brief      Read the button and detect a change.
 *  @param work Unused
 */
void DebounceHandler(k_work *work)
{
    const bool pressed = gpio_pin_get_dt(&sButton) > 0;

    if (pressed && (sHold == Hold::Released)) {
        OnPress();
    } else if ((pressed == false) && (sHold != Hold::Released)) {
        OnRelease();
    }
}

/** @brief      Report the warning and then the factory reset while the button stays pressed.
 *  @param work Unused
 */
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

/** @brief      Report a single short press.
 *  @param work Unused
 */
void ClickHandler(k_work *work)
{
    if (sClickPending) {
        sClickPending = false;
        sCallback(Button::Event::Click);
    }
}

/** @brief          Interrupt of the button, restarts the debounce time.
 *  @param port     Unused
 *  @param callback Unused
 *  @param pins     Unused
 */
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

    if (gpio_is_ready_dt(&sButton) == false) {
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
