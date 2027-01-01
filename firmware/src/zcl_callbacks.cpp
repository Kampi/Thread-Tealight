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

#include "app_task.h"
#include "light.h"

#include <app-common/zap-generated/attributes/Accessors.h>
#include <app-common/zap-generated/ids/Attributes.h>
#include <app-common/zap-generated/ids/Clusters.h>
#include <app/ConcreteAttributePath.h>

using namespace ::chip;
using namespace ::chip::app::Clusters;

/** @brief       Called by the Matter stack for each changed attribute. Passes on/off, brightness and candle effect to
 * the LED.
 *  @param path  Endpoint, cluster and attribute
 *  @param type  Type of the attribute
 *  @param size  Size of the value in bytes
 *  @param value New value
 */
void MatterPostAttributeChangeCallback(const app::ConcreteAttributePath &path, uint8_t type, uint16_t size,
                                       uint8_t *value)
{
    if ((path.mClusterId == OnOff::Id) && (path.mAttributeId == OnOff::Attributes::OnOff::Id)) {
        if (path.mEndpointId == AppTask::kLightEndpoint) {
            Light::SetOn(*value != 0);
            if (*value != 0) {
                AppTask::OnLightOn();
            }
        } else if (path.mEndpointId == AppTask::kCandleEndpoint) {
            Light::SetCandle(*value != 0);
        }
    } else if ((path.mClusterId == LevelControl::Id) &&
               (path.mAttributeId == LevelControl::Attributes::CurrentLevel::Id) &&
               (path.mEndpointId == AppTask::kLightEndpoint)) {
        /* 255 is 'null' */
        if (*value <= 254) {
            Light::SetLevel(*value);
        }
    }
}

/** @brief          Called during the initialization of the server, restores the saved state.
 *  @param endpoint Endpoint of the on/off cluster
 */
void emberAfOnOffClusterInitCallback(EndpointId endpoint)
{
    bool on = false;

    if (OnOff::Attributes::OnOff::Get(endpoint, &on) != Protocols::InteractionModel::Status::Success) {
        return;
    }

    if (endpoint == AppTask::kCandleEndpoint) {
        Light::SetCandle(on);
    } else if (endpoint == AppTask::kLightEndpoint) {
        app::DataModel::Nullable<uint8_t> level;

        if ((LevelControl::Attributes::CurrentLevel::Get(endpoint, level) ==
             Protocols::InteractionModel::Status::Success) &&
            (level.IsNull() == false)) {
            Light::SetLevel(level.Value());
        }

        Light::SetOn(on);
    }
}
