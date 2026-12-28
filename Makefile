
.PHONY: all configure build flash clean

BUILD_DIR := build
BUILD_TYPE ?= Debug
TOOLCHAIN := cmake/arm-gcc.cmake
FIRMWARE := $(BUILD_DIR)/control_led.elf

all: build

configure:
	cmake -S . -B $(BUILD_DIR) \
		-DCMAKE_TOOLCHAIN_FILE=$(TOOLCHAIN) \
		-DCMAKE_BUILD_TYPE=$(BUILD_TYPE) \
		-DCMAKE_EXPORT_COMPILE_COMMANDS=ON

build: configure
	cmake --build $(BUILD_DIR) --parallel

flash: build
	openocd -f interface/stlink.cfg \
		-f target/stm32f4x.cfg \
		-c "program $(FIRMWARE) verify reset exit"

clean:
	cmake -E rm -rf $(BUILD_DIR)
