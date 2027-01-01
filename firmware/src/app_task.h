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

#include <platform/CHIPDeviceLayer.h>

/** @brief Application of the tealight. Connects the Matter stack with the light, the battery and the button.
 */
class AppTask {
public:
    static constexpr chip::EndpointId kRootEndpoint = 0; /**< Root node and power source */
    static constexpr chip::EndpointId kLightEndpoint = 1; /**< Dimmable light */
    static constexpr chip::EndpointId kCandleEndpoint = 2; /**< Switch for the candle effect */

    /** @brief  Get the only instance of the application.
     *  @return Application
     */
    static AppTask &Instance()
    {
        static AppTask sInstance;
        return sInstance;
    }

    /** @brief  Initialize the tealight and process the events. Only returns in case of an error.
     *  @return Error code
     */
    CHIP_ERROR Run();

    /** @brief Must be called when the light was switched on. Switches it off again if the cell is empty. Only call it
     * from the Matter thread.
     */
    static void OnLightOn();

private:
    /** @brief  Initialize the light, the Matter server, the button and the battery measurement.
     *  @return Error code
     */
    CHIP_ERROR Init();
};
