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

/** @brief Measurement of the NiMH cell and control of the charger (BQ25172).
 */
namespace Battery
{
/** @brief State of the charger.
 */
enum class Charge : uint8_t {
    NotCharging, /**< The tealight is not on the pad or the charger is off */
    Charging, /**< The charger is active */
    Full, /**< On the pad, the charger is finished */
    Fault, /**< The charger or the firmware detected a fault */
};

/** @brief Result of a measurement.
 */
struct Status {
    uint16_t voltage; /**< Cell voltage in mV */
    uint8_t percent; /**< Estimated state of charge */
    bool empty; /**< The cell is empty, the light must be off */
    bool onPad; /**< The tealight is on the charging pad */
    Charge charge; /**< State of the charger */
};

/** @brief          Called by the system work queue after each measurement.
 *  @param status   New battery status
 */
using Callback = void (*)(const Status &status);

/** @brief          Initialize the measurement and start with the first one.
 *  @param callback Called after each measurement
 *  @return         0 when successful
 */
int Init(Callback callback);
} // namespace Battery
