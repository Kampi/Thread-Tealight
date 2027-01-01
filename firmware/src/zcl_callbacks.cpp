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

/* Called by the Matter stack for each changed attribute */
void MatterPostAttributeChangeCallback(const app::ConcreteAttributePath &path, uint8_t type, uint16_t size,
                                       uint8_t *value)
{
    if ((path.mClusterId == OnOff::Id) && (path.mAttributeId == OnOff::Attributes::OnOff::Id)) {
        if (path.mEndpointId == AppTask::kLightEndpoint) {
            Light::SetOn(*value != 0);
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

/* Called during the initialization of the server: restore the saved state */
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
            !level.IsNull()) {
            Light::SetLevel(level.Value());
        }

        Light::SetOn(on);
    }
}
