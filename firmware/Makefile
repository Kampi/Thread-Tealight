SHELL := /bin/bash

# Machine-local toolchain environment (PATH/PYTHONHOME/... for the NCS
# toolchain matching NCS_DIR). Gitignored - see toolchain.mk.example.
-include toolchain.mk

# Matter needs the full nRF Connect SDK (connectedhomeip, openthread, ...),
# several GB. Instead of a per-project west workspace we build against an
# existing NCS install (Toolchain Manager / nrfutil sdk-manager layout).
NCS_DIR ?= $(HOME)/ncs/v3.0.0
export ZEPHYR_BASE := $(NCS_DIR)/zephyr
WEST := cd $(NCS_DIR) && west

BOARD   ?= tealight/nrf54l15/cpuapp
APP_DIR := $(CURDIR)

# release (default): no log output, resets after a fatal error
# debug:             debug.conf, log output over RTT
# Same build directories as the presets in CMakePresets.json
VARIANT ?= release
ifeq ($(VARIANT),debug)
VARIANT_ARGS := -DEXTRA_CONF_FILE=$(APP_DIR)/debug.conf
endif
BUILD_DIR := $(CURDIR)/build_$(VARIANT)

# J-Link serial of the programmer, only needed with several probes attached.
SNR ?=

.PHONY: build flash erase-flash menuconfig qrcode clean

build:
	$(WEST) build -b $(BOARD) -d $(BUILD_DIR) -s $(APP_DIR) --sysbuild -- -DBOARD_ROOT=$(APP_DIR) $(VARIANT_ARGS)

# First flash: writes MCUboot, app and factory data (pairing code,
# discriminator, DAC) and wipes everything else incl. the test firmware of the
# module, the Matter fabric and the Thread credentials (= full factory reset).
erase-flash:
	$(WEST) flash -d $(BUILD_DIR) --erase $(if $(SNR),--dev-id $(SNR))

# Later flashes: only the signed app image (MCUboot primary slot). Factory data
# and settings (Matter fabric, Thread dataset) stay untouched, no
# re-commissioning needed.
flash:
	nrfutil device program $(if $(SNR),--serial-number $(SNR)) \
		--firmware $(BUILD_DIR)/firmware/zephyr/zephyr.signed.hex \
		--options chip_erase_mode=ERASE_RANGES_TOUCHED_BY_FIRMWARE,reset=RESET_SYSTEM

menuconfig:
	$(WEST) build -d $(BUILD_DIR) -t menuconfig

# Prints the onboarding QR code payload (MT:...) generated with the
# factory data. A scannable PNG is next to it: factory_data.png
qrcode:
	@cat $(BUILD_DIR)/firmware/zephyr/factory_data.txt 2>/dev/null || echo "No factory data - run 'make build' first."
	@echo; echo "QR code image: $(BUILD_DIR)/firmware/zephyr/factory_data.png"

clean:
	rm -rf $(CURDIR)/build_release $(CURDIR)/build_debug
