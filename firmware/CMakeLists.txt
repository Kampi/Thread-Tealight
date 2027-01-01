cmake_minimum_required(VERSION 3.20.0)

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})

project(tealight)

include(${ZEPHYR_CONNECTEDHOMEIP_MODULE_DIR}/config/nrfconnect/app/enable-gnu-std.cmake)
include(${ZEPHYR_CONNECTEDHOMEIP_MODULE_DIR}/src/app/chip_data_model.cmake)

# Common code of the Matter samples. 'source_common.cmake' is not used, because it also adds the
# LEDs and buttons of the development kits
set(MATTER_COMMON_DIR ${ZEPHYR_NRF_MODULE_DIR}/samples/matter/common/src)

target_include_directories(app PRIVATE
    src
    src/zap
    ${MATTER_COMMON_DIR}
)

target_sources(app PRIVATE
    src/main.cpp
    src/app_task.cpp
    src/battery.cpp
    src/button.cpp
    src/light.cpp
    src/zcl_callbacks.cpp
    ${MATTER_COMMON_DIR}/app/matter_event_handler.cpp
    ${MATTER_COMMON_DIR}/app/matter_init.cpp
    ${MATTER_COMMON_DIR}/app/task_executor.cpp
)

target_sources_ifdef(CONFIG_CHIP_OTA_REQUESTOR app PRIVATE
    ${MATTER_COMMON_DIR}/dfu/ota/ota_util.cpp
)

target_sources_ifdef(CONFIG_NCS_SAMPLE_MATTER_WATCHDOG app PRIVATE
    ${MATTER_COMMON_DIR}/watchdog/watchdog.cpp
)

target_sources_ifdef(CONFIG_NCS_SAMPLE_MATTER_TEST_EVENT_TRIGGERS app PRIVATE
    ${MATTER_COMMON_DIR}/event_triggers/event_triggers.cpp
    ${MATTER_COMMON_DIR}/event_triggers/default_event_triggers.cpp
)

chip_configure_data_model(app
    INCLUDE_SERVER
    BYPASS_IDL
    GEN_DIR ${CMAKE_CURRENT_SOURCE_DIR}/src/zap/zap-generated
    ZAP_FILE ${CMAKE_CURRENT_SOURCE_DIR}/src/zap/tealight.zap
)
