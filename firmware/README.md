# Thread-Tealight Firmware

Matter over Thread firmware for the Thread-Tealight (Fanstel BM15C with the nRF54L15).

## Table of Contents

- [Thread-Tealight Firmware](#thread-tealight-firmware)
  - [Table of Contents](#table-of-contents)
  - [Features](#features)
  - [Build and Flash](#build-and-flash)
    - [Command Line](#command-line)
    - [Visual Studio Code](#visual-studio-code)
  - [Pairing](#pairing)
  - [Operation](#operation)
  - [Matter Data Model](#matter-data-model)
  - [Battery and Charger](#battery-and-charger)
  - [Firmware Update](#firmware-update)
  - [Options](#options)
  - [Directory Breakdown](#directory-breakdown)

## Features

- Dimmable light with a candle effect. The three chips of the warm white LED flicker independently
- Sleepy end device (MTD): polls its Thread parent once per second, so the light reacts after up to one second
- Battery voltage, state of charge and charge state in the Matter controller
- Protection against deep discharge and against charging a cell that is not a NiMH cell
- Update over Thread without an external flash (MCUboot with a compressed image)

## Build and Flash

Requirements:

- nRF Connect SDK v3.0.0 with its toolchain
- J-Link or another programmer with SWD, connected to `X801`
- Visual Studio Code with the *nRF Connect for VS Code Extension Pack* (only for the build in the editor)

### Command Line

Copy `toolchain.mk.example` to `toolchain.mk` and set the path of the toolchain v3.0.0. Then:

```bash
make build                  # release, output in build_release
make build VARIANT=debug    # debug, output in build_debug
make erase-flash            # first flash, removes the test firmware of the module
make flash                  # later flashes, keeps the pairing and the Thread network
make qrcode                 # QR code for the pairing
```

| Variable | Default | Description |
| -------- | ------- | ----------- |
| `NCS_DIR` | `~/ncs/v3.0.0` | nRF Connect SDK |
| `VARIANT` | `release` | `release` or `debug` |
| `SNR` | - | Serial number of the J-Link, needed with several programmers |

### Visual Studio Code

1. Open the directory `firmware` in Visual Studio Code
2. Select the SDK and the toolchain v3.0.0 in the *nRF Connect* view
3. Add a build configuration for the application and select the CMake preset `release` or `debug`
4. Generate and build the configuration
5. Use *Erase and Flash to Board* for the first time. It removes the test firmware of the module

Without the presets use the board target `tealight/nrf54l15/cpuapp` and, for the debug build, the extra Kconfig fragment
`debug.conf`.

| Preset | Description |
| ------ | ----------- |
| `release` | No log output, resets after a fatal error |
| `debug` | Log output over RTT, stops after a fatal error |

Open a local directory or a mapped network drive on Windows. The build doesn't work with a network path that starts with `\\`,
because the Windows command line doesn't support it. Keep the path short, the build creates long path names.

## Pairing

The tealight starts the pairing mode for 15 minutes after the power on, as long as it isn't part of a network. The LED
breathes slowly while the pairing mode is active and the light is off. A Thread border router is required.

Manual pairing code: `34970112332`

This is the public test code of the Matter SDK. The firmware also uses the test vendor ID `0xFFF1` and test certificates, so the
controller reports an uncertified device.

## Operation

| Action | Function |
| ------ | -------- |
| Short press | Light on or off |
| Two short presses | Candle effect on or off |
| Hold for 3 s, then release | Start the pairing mode (only without a network) |
| Hold for 10 s | Factory reset. The LED blinks fast after 7 s, release the button to cancel |

Three short and dim flashes after a press mean that the battery is empty. A controller can't switch the light on either,
it reports "off" again right away.

## Matter Data Model

| Endpoint | Device type | Function |
| -------- | ----------- | -------- |
| 0 | Root node, power source | Battery voltage, state of charge, charge state |
| 1 | Dimmable light | Light |
| 2 | On/off plug-in unit | Candle effect |

The data model is defined in `src/zap/tealight.zap`. The files in `src/zap/zap-generated` are generated from it with ZAP
(`west zap-gui` and `west zap-generate` of the nRF Connect SDK). Don't edit them.

## Battery and Charger

- The firmware measures the cell every 5 minutes and every 30 s on the charging pad. Without a charge cycle it detects the pad
  with the next measurement
- The state of charge is estimated from the cell voltage. The discharge curve of a NiMH cell is flat, so the value is only
  a rough indication
- Below 1.0 V the firmware switches the light off. It can be switched on again on the pad or above 1.2 V
- Above 1.6 V on the pad the firmware stops the charger until the tealight leaves the pad

## Firmware Update

`dfu_multi_image.bin` and the Matter OTA image `matter.ota` are created in the build directory. The new image is stored compressed in the
internal memory. Increase the version in `VERSION` for each update.

## Options

The options are in the menu *Tealight* of the Kconfig editor.

| Option | Default | Description |
| ------ | ------- | ----------- |
| `CONFIG_TEALIGHT_RGB_LED` | `n` | RGB LED instead of the warm white LED |
| `CONFIG_TEALIGHT_BATTERY_INTERVAL_S` | 300 | Interval of the battery measurement |
| `CONFIG_TEALIGHT_BATTERY_PAD_INTERVAL_S` | 30 | Interval of the battery measurement on the pad |
| `CONFIG_TEALIGHT_BATTERY_EMPTY_MV` | 1000 | Cell voltage that switches the light off |
| `CONFIG_TEALIGHT_BATTERY_RECOVERED_MV` | 1200 | Cell voltage that allows the light again |
| `CONFIG_TEALIGHT_BATTERY_CHARGE_LIMIT_MV` | 1600 | Cell voltage that stops the charger |
| `CONFIG_TEALIGHT_PAD_PRESENT_MV` | 3000 | Input voltage that is detected as charging pad |

## Directory Breakdown

- **`boards/kampi/tealight`**: Board definition with the pin assignment
- **`src`**: Application
  - **`app_task`**: Matter stack, button functions and battery status
  - **`light`**: LED with fading, candle effect and indications
  - **`battery`**: Battery measurement and charger
  - **`button`**: Button events
  - **`zap`**: Matter data model
- **`sysbuild/mcuboot`**: Configuration of the bootloader
- **`Makefile`**, **`toolchain.mk.example`**: Build on the command line
- **`CMakePresets.json`**: Build configurations for the nRF Connect extension
- **`pm_static.yml`**: Memory layout
- **`prj.conf`**, **`debug.conf`**: Configuration of the firmware
