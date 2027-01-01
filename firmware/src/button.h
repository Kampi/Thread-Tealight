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

#pragma once

#include <cstdint>

/** @brief Button of the tealight (SW801).
 */
namespace Button
{
/** @brief Events of the button.
 */
enum class Event : uint8_t {
    Click, /**< Short press */
    DoubleClick, /**< Two short presses */
    PairingHold, /**< Released after at least 3 s */
    ResetWarning, /**< Pressed for 7 s, the reset follows if the button stays pressed */
    ResetCancel, /**< Released after the warning */
    Reset, /**< Pressed for 10 s */
};

/** @brief          Called by the system work queue.
 *  @param event    Button event
 */
using Callback = void (*)(Event event);

/** @brief          Initialize the button.
 *  @param callback Called for each event
 *  @return         0 when successful
 */
int Init(Callback callback);
} // namespace Button
