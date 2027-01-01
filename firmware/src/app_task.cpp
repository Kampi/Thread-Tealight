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

#include "battery.h"
#include "button.h"
#include "light.h"

#include "app/matter_init.h"
#include "app/task_executor.h"

#include <app-common/zap-generated/attributes/Accessors.h>
#include <app/DeferredAttributePersistenceProvider.h>
#include <app/clusters/identify-server/identify-server.h>
#include <app/clusters/on-off-server/on-off-server.h>
#include <app/clusters/power-source-server/power-source-server.h>
#include <app/server/Server.h>

#include <zephyr/logging/log.h>

LOG_MODULE_DECLARE(app, CONFIG_CHIP_APP_LOG_LEVEL);

using namespace ::chip;
using namespace ::chip::app;
using namespace ::chip::app::Clusters;
using namespace ::chip::DeviceLayer;

namespace
{
/** @brief The cell is empty, so the light stays off. Only used by the Matter thread.
 */
bool sBatteryEmpty;

/** @brief The controller identifies the tealight. Only used by the Matter thread.
 */
bool sIdentify;

/** @brief The button is held and the factory reset follows. Only used by the Matter thread.
 */
bool sResetWarning;

/** @brief Identify cluster of the light, the LED blinks until the controller stops it.
 */
::Identify sIdentifyLight = {
    AppTask::kLightEndpoint,
    [](::Identify *) {
        sIdentify = true;
        Light::SetIndication(Light::Indication::Identify);
    },
    [](::Identify *) {
        sIdentify = false;
        Light::SetIndication(Light::Indication::None);
    },
    Clusters::Identify::IdentifyTypeEnum::kLightOutput,
};

/** @brief Brightness that is saved with a delay.
 */
DeferredAttribute sCurrentLevel(ConcreteAttributePath(AppTask::kLightEndpoint, LevelControl::Id,
                                                      LevelControl::Attributes::CurrentLevel::Id));

/** @brief Saves the brightness 5 s after the last change, so a fade doesn't wear the memory.
 */
DeferredAttributePersistenceProvider sPersistenceProvider(Server::GetInstance().GetDefaultAttributePersister(),
                                                          Span<DeferredAttribute>(&sCurrentLevel, 1),
                                                          System::Clock::Milliseconds32(5000));

/** @brief Show the indication with the highest priority: factory reset, identify, pairing mode, none.
 */
void UpdateIndication()
{
    if (sResetWarning) {
        Light::SetIndication(Light::Indication::Reset);
    } else if (sIdentify) {
        Light::SetIndication(Light::Indication::Identify);
    } else if (ConnectivityMgr().IsBLEAdvertising()) {
        Light::SetIndication(Light::Indication::Pairing);
    } else {
        Light::SetIndication(Light::Indication::None);
    }
}

/** @brief       Event handler of the Matter stack, shows the pairing mode while BLE advertising is active.
 *  @param event Event of the Matter stack
 */
void OnMatterEvent(const ChipDeviceEvent *event, intptr_t)
{
    if (event->Type == DeviceEventType::kCHIPoBLEAdvertisingChange) {
        UpdateIndication();
    }
}

/** @brief Start the pairing mode. Does nothing if the tealight is already part of a network.
 */
void OpenPairingWindow()
{
    if (Server::GetInstance().GetFabricTable().FabricCount() != 0) {
        LOG_INF("Already paired. Use the controller to add another one");
        return;
    }

    if (ConnectivityMgr().IsBLEAdvertisingEnabled()) {
        return;
    }

    if (Server::GetInstance().GetCommissioningWindowManager().OpenBasicCommissioningWindow() != CHIP_NO_ERROR) {
        LOG_ERR("Cannot open the pairing window");
    }
}

/** @brief       Execute the function of a button event. Runs in the Matter thread.
 *  @param event Button event
 */
void HandleButton(Button::Event event)
{
    switch (event) {
    case Button::Event::Click:
        if (sBatteryEmpty) {
            Light::SetIndication(Light::Indication::BatteryEmpty);
        } else {
            OnOffServer::Instance().setOnOffValue(AppTask::kLightEndpoint, OnOff::Commands::Toggle::Id, false);
        }
        break;
    case Button::Event::DoubleClick:
        OnOffServer::Instance().setOnOffValue(AppTask::kCandleEndpoint, OnOff::Commands::Toggle::Id, false);
        break;
    case Button::Event::PairingHold:
        OpenPairingWindow();
        break;
    case Button::Event::ResetWarning:
        sResetWarning = true;
        UpdateIndication();
        break;
    case Button::Event::ResetCancel:
        sResetWarning = false;
        UpdateIndication();
        break;
    case Button::Event::Reset:
        LOG_INF("Factory reset");
        Server::GetInstance().ScheduleFactoryReset();
        break;
    }
}

/** @brief       Button callback (system work queue), passes the event to the Matter thread.
 *  @param event Button event
 */
void OnButton(Button::Event event)
{
    SystemLayer().ScheduleLambda([event] { HandleButton(event); });
}

/** @brief Switch the light off if the cell is empty, so the reported state matches the LED. Runs in the Matter thread.
 */
void KeepOffIfEmpty()
{
    bool on = false;

    OnOff::Attributes::OnOff::Get(AppTask::kLightEndpoint, &on);
    if (sBatteryEmpty && on) {
        LOG_WRN("Battery empty, light switched off");
        OnOffServer::Instance().setOnOffValue(AppTask::kLightEndpoint, OnOff::Commands::Off::Id, false);
    }
}

/** @brief        Update the power source cluster and switch the light off if the cell is empty. Runs in the Matter
 * thread.
 *  @param status New battery status
 */
void HandleBattery(const Battery::Status &status)
{
    using namespace PowerSource;

    BatChargeLevelEnum level = BatChargeLevelEnum::kOk;
    BatChargeStateEnum state = BatChargeStateEnum::kIsNotCharging;

    if (status.empty) {
        level = BatChargeLevelEnum::kCritical;
    } else if (status.percent < 20) {
        level = BatChargeLevelEnum::kWarning;
    }

    if (status.charge == Battery::Charge::Charging) {
        state = BatChargeStateEnum::kIsCharging;
    } else if (status.charge == Battery::Charge::Full) {
        state = BatChargeStateEnum::kIsAtFullCharge;
    }

    /* The attribute uses steps of 0.5 % */
    Attributes::BatPercentRemaining::Set(AppTask::kRootEndpoint, static_cast<uint8_t>(status.percent * 2));
    Attributes::BatVoltage::Set(AppTask::kRootEndpoint, static_cast<uint32_t>(status.voltage));
    Attributes::BatChargeLevel::Set(AppTask::kRootEndpoint, level);
    Attributes::BatChargeState::Set(AppTask::kRootEndpoint, state);

    if (status.empty != sBatteryEmpty) {
        sBatteryEmpty = status.empty;
        Light::SetBlocked(sBatteryEmpty);
    }

    /* Keeps the light off after the next charge, too */
    KeepOffIfEmpty();
}

/** @brief        Battery callback (system work queue), passes the status to the Matter thread.
 *  @param status New battery status
 */
void OnBattery(const Battery::Status &status)
{
    SystemLayer().ScheduleLambda([status] { HandleBattery(status); });
}
} // namespace

void AppTask::OnLightOn()
{
    /* The server is still processing the command, so switch off afterwards */
    if (sBatteryEmpty) {
        SystemLayer().ScheduleLambda([] { KeepOffIfEmpty(); });
    }
}

CHIP_ERROR AppTask::Init()
{
    /* The server reads the saved state of the light during its initialization */
    VerifyOrReturnError(Light::Init() == 0, CHIP_ERROR_INCORRECT_STATE, LOG_ERR("Cannot initialize the light"));

    ReturnErrorOnFailure(Nrf::Matter::PrepareServer(Nrf::Matter::InitData{ .mPostServerInitClbk = [] {
        static EndpointId sPoweredEndpoints[] = { kRootEndpoint, kLightEndpoint, kCandleEndpoint };

        SetAttributePersistenceProvider(&sPersistenceProvider);

        return PowerSourceServer::Instance().SetEndpointList(kRootEndpoint, Span<EndpointId>(sPoweredEndpoints));
    } }));
    ReturnErrorOnFailure(Nrf::Matter::RegisterEventHandler(OnMatterEvent, 0));
    ReturnErrorOnFailure(Nrf::Matter::StartServer());

    VerifyOrReturnError(Button::Init(OnButton) == 0, CHIP_ERROR_INCORRECT_STATE,
                        LOG_ERR("Cannot initialize the button"));
    VerifyOrReturnError(Battery::Init(OnBattery) == 0, CHIP_ERROR_INCORRECT_STATE,
                        LOG_ERR("Cannot initialize the ADC"));

    return CHIP_NO_ERROR;
}

CHIP_ERROR AppTask::Run()
{
    ReturnErrorOnFailure(Init());

    while (true) {
        Nrf::DispatchNextTask();
    }

    return CHIP_NO_ERROR;
}
