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

/** @brief  LED of the tealight with fading, candle effect and indications.
 *          All functions can be called from every thread. The LED is only accessed by the system work queue.
 */
namespace Light
{
/** @brief Indications that replace the normal light.
 */
enum class Indication : uint8_t {
    None,           /**< Normal light */
    Pairing,        /**< Slow breathing, only visible while the light is off */
    Identify,       /**< Slow blinking */
    Reset,          /**< Fast blinking, the factory reset follows */
    BatteryEmpty,   /**< Three short and dim flashes */
};

/** @brief  Initialize the PWM and switch the LED off.
 *  @return 0 when successful
 */
int Init();

/** @brief      Switch the light on or off.
 *  @param on   true to switch the light on
 */
void SetOn(bool on);

/** @brief          Set the brightness.
 *  @param level    Brightness from 1 to 254
 */
void SetLevel(uint8_t level);

/** @brief          Switch the candle effect on or off.
 *  @param enable   true for a flickering light, false for a constant light
 */
void SetCandle(bool enable);

/** @brief          Block the light, e.g. because the battery is empty. Indications are still possible.
 *  @param block    true to block the light
 */
void SetBlocked(bool block);

/** @brief              Start or stop an indication.
 *  @param indication   Indication or 'None' for the normal light
 */
void SetIndication(Indication indication);
}
