.PHONY: all configure build flash clean

BUILD_DIR := build
TOOLCHAIN := cmake/arm-gcc.cmake
FIRMWARE := $(BUILD_DIR)/control_led.elf

all: build

configure:
	@if [ ! -f "$(BUILD_DIR)/CMakeCache.txt" ]; then \
		cmake -S . -B $(BUILD_DIR) -DCMAKE_TOOLCHAIN_FILE=$(TOOLCHAIN); \
	else \
		cmake -S . -B $(BUILD_DIR); \
	fi

build: configure
	cmake --build $(BUILD_DIR)

flash: build
	openocd -f interface/stlink.cfg \
	        -f target/stm32f4x.cfg \
	        -c "program $(FIRMWARE) verify reset exit"

clean:
	rm -rf $(BUILD_DIR)
