# Build System — Make, CMake and ARM GCC

This guide describes the existing build configuration for the STM32F4 Discovery
firmware. Ubuntu is the development host; the ARM Cortex-M4 is the target.

## 1. Overview

| Tool | Responsibility |
| --- | --- |
| GNU Make | User-facing commands such as make build and make flash |
| CMake | Reads the build definitions and generates native build rules |
| ARM GCC | Cross-compiles C and assembly into ARM machine code |
| Linker | Combines objects and libraries using the MCU memory layout |
| ARM objcopy / size | Produces the raw binary and reports section sizes |
| OpenOCD | Programs and verifies the MCU through ST-LINK |
| GDB | Debugs the executable on the target |

CMake is a build configuration generator, not a compiler. The root Makefile is
a small command interface that invokes CMake and OpenOCD. In the current Ubuntu
environment, CMake generates Unix Makefiles, which explains the nested gmake
messages in the build output.

```mermaid
flowchart TD
    M["make build"] --> C["CMake configure"]
    T["cmake/arm-gcc.cmake"] --> C
    R["Root CMakeLists.txt"] --> C
    A["app/CMakeLists.txt"] --> C
    C --> B["Generated build rules in build/"]
    B --> GCC["arm-none-eabi-gcc"]
    SRC["C and assembly sources"] --> GCC
    GCC --> OBJ["Objects and libapp_logic.a"]
    OBJ --> LD["Linker"]
    L["Flash linker script"] --> LD
    LD --> ELF["control_led.elf"]
    ELF --> BIN["objcopy: control_led.bin"]
    ELF --> SIZE["size: section report"]
    ELF --> O["make flash: OpenOCD"]
    O --> MCU["ST-LINK / STM32F407"]
```

## 2. Build files

| File | Purpose |
| --- | --- |
| [Makefile](../Makefile) | User-facing build, flash and clean targets |
| [CMakeLists.txt](../CMakeLists.txt) | Firmware target, compiler/linker options and output artifacts |
| [app/CMakeLists.txt](../app/CMakeLists.txt) | Builds the FSM and guard logic into a library |
| [cmake/arm-gcc.cmake](../cmake/arm-gcc.cmake) | Selects the ARM cross-compilation tools |
| [stm32f407vgtx_flash.ld](../stm32f407vgtx_flash.ld) | Active linker script for executing firmware from Flash |
| [stm32f407vgtx_ram.ld](../stm32f407vgtx_ram.ld) | Alternative memory layout; not used by the normal build |
| [startup/startup_stm32f407vgtx.s](../startup/startup_stm32f407vgtx.s) | CPU reset entry, C runtime initialization and interrupt vectors |

## 3. Understanding the Makefile

### 3.1 Variables

```makefile
BUILD_DIR := build
BUILD_TYPE ?= Debug
TOOLCHAIN := cmake/arm-gcc.cmake
FIRMWARE := $(BUILD_DIR)/control_led.elf
```

- `:=` defines an immediately expanded variable.
- `?=` sets a default only if the variable is not already defined.
- `$(...)` expands a Make variable.

The default firmware is a Debug build. It can be changed without editing the
Makefile: `make build BUILD_TYPE=Release`. When flashing a Release build, use
`make flash BUILD_TYPE=Release`; otherwise the flash target invokes the default
Debug build again.

### 3.2 Targets and dependencies

```makefile
.PHONY: all configure build flash clean
all: build
```

A phony target is an action name rather than a file to be generated. This prevents
Make from treating a directory or file named build or clean as proof that the
action is up to date.

```mermaid
flowchart LR
    ALL["all"] --> B["build"]
    F["flash"] --> B
    B --> C["configure"]
    CLEAN["clean (independent)"]
```

Dependencies execute before the target's recipe. Therefore make flash configures
and builds before programming the board.

> Makefile recipe lines start with a TAB, not ordinary indentation spaces.

### 3.3 Configure

```makefile
configure:
	cmake -S . -B $(BUILD_DIR) \
		-DCMAKE_TOOLCHAIN_FILE=$(TOOLCHAIN) \
		-DCMAKE_BUILD_TYPE=$(BUILD_TYPE) \
		-DCMAKE_EXPORT_COMPILE_COMMANDS=ON
```

| Argument | Meaning |
| --- | --- |
| `-S .` | Read configuration from the repository root. |
| `-B build` | Put generated files in a separate build directory. |
| `-DCMAKE_TOOLCHAIN_FILE=...` | Load the ARM toolchain file on initial setup. |
| `-DCMAKE_BUILD_TYPE=Debug` | Select Debug settings for this single-configuration build. |
| `-DCMAKE_EXPORT_COMPILE_COMMANDS=ON` | Export exact compilation commands for tooling. |

Configuration produces CMakeCache.txt, generated Makefiles and metadata. It
does not by itself compile the full firmware.

### 3.4 Build

```makefile
build: configure
	cmake --build $(BUILD_DIR) --parallel
```

CMake invokes its generated build system. Only out-of-date sources are normally
recompiled (incremental build). The first build after make clean recompiles
everything. Independent compilation jobs can run in parallel; linking waits
for their outputs.

### 3.5 Flash

```makefile
flash: build
	openocd -f interface/stlink.cfg \
	        -f target/stm32f4x.cfg \
	        -c "program $(FIRMWARE) verify reset exit"
```

The interface script selects ST-LINK; the target script selects the STM32F4
family. OpenOCD programs the ELF using its load addresses, verifies the write,
resets the target and exits.

Build does not require the board to be connected, but flash does. Close active
IDE/GDB debug sessions first to avoid competition for ST-LINK.

### 3.6 Clean

```makefile
clean:
	cmake -E rm -rf $(BUILD_DIR)
```

Removes generated build files, not project sources. It also removes the CMake
cache, so the next build configures the toolchain again.

## 4. The ARM cross-compilation toolchain

File: cmake/arm-gcc.cmake.

```cmake
set(CMAKE_SYSTEM_NAME Generic)
set(CMAKE_SYSTEM_PROCESSOR arm)
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)

set(CMAKE_C_COMPILER arm-none-eabi-gcc)
set(CMAKE_ASM_COMPILER arm-none-eabi-gcc)
set(CMAKE_OBJCOPY arm-none-eabi-objcopy)
set(CMAKE_SIZE arm-none-eabi-size)
```

| Setting | Explanation |
| --- | --- |
| Generic | The target is bare metal, not a Linux executable. |
| arm | Identifies the target processor family. |
| STATIC_LIBRARY | Allows compiler checks without linking a complete MCU executable requiring startup and a linker script. |
| CMAKE_C_COMPILER | Selects the ARM C compiler rather than Ubuntu's native GCC. |
| CMAKE_ASM_COMPILER | Uses that compiler driver for assembly. |
| CMAKE_OBJCOPY | Selects the target-format conversion tool. |
| CMAKE_SIZE | Selects the ARM section-size reporting tool. |

The CPU flags in the main CMake file select Cortex-M4 specifically. If changing
compiler or toolchain, start with a clean build directory to avoid stale cache
settings.

## 5. The root CMakeLists.txt

### 5.1 Project and architecture

```cmake
cmake_minimum_required(VERSION 3.22)
project(control_led C ASM)
set(CMAKE_C_STANDARD 11)

set(MCU_FLAGS
    -mcpu=cortex-m4
    -mthumb
    -mfloat-abi=soft
)
```

CMake 3.22 or later is required. Both C and assembly are enabled, because startup
is written in assembly. C11 is requested for C sources.

- `-mcpu=cortex-m4`: target the processor core.
- `-mthumb`: select Thumb instructions.
- `-mfloat-abi=soft`: software floating point and soft-float ABI. The firmware
  does not configure the hardware FPU.

All linked objects must use compatible target/ABI flags.

### 5.2 Subdirectory and executable target

```cmake
add_subdirectory(app)

add_executable(control_led.elf
    core/src/main.c
    core/src/syscalls.c
    core/src/sysmem.c
    drivers/gpio/src/gpio.c
    drivers/time/src/time.c
    drivers/user_button/src/user_button.c
    app/src/app.c
    app/src/button.c
    app/src/can_loopback.c
    app/src/hal_wrapper.c
    app/src/led.c
    startup/startup_stm32f407vgtx.s
)
```

A target is a named build product. The executable target lists its sources
explicitly. FSM and guard sources are instead compiled by the app_logic library
target described below. A header is not compiled independently; it is included
by C source files during preprocessing.

### 5.3 Header search paths

```cmake
target_include_directories(control_led.elf PRIVATE
    app/inc
    core/inc
    drivers/gpio/inc
    drivers/time/inc
    drivers/user_button/inc
)
```

Tells the compiler where to find declarations such as button.h and stm32f4xx.h.
PRIVATE means the include paths apply to this target itself.

### 5.4 Compiler options

```cmake
target_compile_options(control_led.elf PRIVATE
    ${MCU_FLAGS}
    -Wall
    -Wextra
    -ffunction-sections
    -fdata-sections
)
```

| Flag | Purpose |
| --- | --- |
| -Wall -Wextra | Enables common compiler warnings. |
| -ffunction-sections | Places functions into individual sections. |
| -fdata-sections | Places data into individual sections. |

The last two options enable more precise elimination of unused sections during
linking. The selected build type also contributes compiler flags. Inspect the
actual settings in build/compile_commands.json or with a verbose build.
The project does not explicitly set -Og or -g3.

### 5.5 Linking and the memory layout

```cmake
target_link_libraries(control_led.elf PRIVATE app_logic)

target_link_options(control_led.elf PRIVATE
    ${MCU_FLAGS}
    -T${CMAKE_SOURCE_DIR}/stm32f407vgtx_flash.ld
    -Wl,--gc-sections
    -Wl,-Map=${CMAKE_BINARY_DIR}/control_led.map
)
```

The linker resolves references between independently compiled objects and
libraries, places code and data at target addresses and creates the ELF.

- -T selects the Flash linker script.
- -Wl, passes an option through GCC to the linker.
- --gc-sections discards unused sections.
- -Map writes the linker map.

The Flash linker script declares the following memory regions:

| Region | Start | Size | Typical purpose |
| --- | --- | --- | --- |
| Flash | 0x08000000 | 1024 KiB | Vector table, program code and read-only data |
| Main SRAM | 0x20000000 | 128 KiB | Runtime data, BSS, heap and stack |
| CCM RAM | 0x10000000 | 64 KiB | Separate core-coupled RAM region |

These are separate regions, not one contiguous 192 KiB RAM range.
Startup uses linker symbols to copy initialized data from Flash into RAM and
clear BSS. See [Firmware Components](components.md) for the reset sequence.

### 5.6 Post-build generation

```cmake
add_custom_command(TARGET control_led.elf POST_BUILD
    COMMAND ${CMAKE_OBJCOPY} -O binary
        $<TARGET_FILE:control_led.elf>
        ${CMAKE_BINARY_DIR}/control_led.bin

    COMMAND ${CMAKE_SIZE} $<TARGET_FILE:control_led.elf>
)
```

The generator expression obtains the actual executable path. After linking,
objcopy creates the raw binary and size prints the section summary. If linking
is not needed during an incremental build, this action need not run again.

## 6. The app_logic library

File: app/CMakeLists.txt.

```cmake
add_library(app_logic
    src/state_machine.c
    src/guards.c
)

target_include_directories(app_logic PUBLIC inc)

target_compile_options(app_logic PRIVATE
    ${MCU_FLAGS}
    -Wall
    -Wextra
    -ffunction-sections
    -fdata-sections
)
```

With the current configuration this produces a static archive
(build/app/libapp_logic.a). The root executable links against it.

PUBLIC exposes the include directory to consumers of the library, whereas
the compile options are PRIVATE to this library.

Although FSM logic is separated into a library, it calls functions supplied by
the firmware's LED, timing and CAN components. It is not currently a standalone
native Linux test executable.

## 7. Build outputs and inspection

| Output | Use |
| --- | --- |
| build/control_led.elf | ARM executable with addressed sections, symbols and Debug information |
| build/control_led.bin | Raw binary image without ELF symbols or section metadata |
| build/control_led.map | Symbol addresses, section placement and memory usage |
| build/app/libapp_logic.a | Archive of FSM and guard objects |
| build/compile_commands.json | Actual compiler invocations per source |
| build/CMakeCache.txt | Cached CMake configuration |

Useful commands:

```bash
arm-none-eabi-size build/control_led.elf
arm-none-eabi-size -A build/control_led.elf
arm-none-eabi-nm -n build/control_led.elf
arm-none-eabi-objdump -h build/control_led.elf
arm-none-eabi-objdump -d -S build/control_led.elf
cmake --build build --verbose
```

The clean Debug build verified on Ubuntu reported:

```text
   text    data     bss     dec     hex
  10296    1408    2648   14352    3810
```

In this conventional size summary, text is code/read-only material, data is
initialized data and bss is zero-initialized storage. Roughly 11,704 bytes of
text + data require storage in the load image; 4,056 bytes of data + BSS require
runtime memory. These are section-summary estimates, not a complete Flash/RAM
capacity audit: consult the map/section listing for placement, alignment,
heap/stack reservation and other sections. The disk size of the Debug ELF
includes metadata and is not the amount of Flash consumed.

## 8. Common workflows

```bash
# Debug build (default)
make build

# Program, verify and reset the board
make flash

# Clean rebuild
make clean
make build

# Release build and flash
make flash BUILD_TYPE=Release

# Configure and build without the root Makefile
cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=cmake/arm-gcc.cmake \
    -DCMAKE_BUILD_TYPE=Debug -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
cmake --build build --parallel
```

The same Debug ELF can be opened in STM32CubeIDE with external build or used
with gdb-multiarch and OpenOCD. There is no need to maintain a second,
IDE-generated firmware build.

## 9. Adding a new component

Suppose a future UART driver has uart.c and uart.h. Add its source and include
directory to the existing executable target in the root CMake file:

```cmake
# Example extension; UART is not implemented in the current repository.
target_sources(control_led.elf PRIVATE drivers/uart/src/uart.c)
target_include_directories(control_led.elf PRIVATE drivers/uart/inc)
```

Then run make build. The Makefile can remain unchanged because it delegates
source and dependency management to CMake.

## 10. Troubleshooting

| Symptom | Check |
| --- | --- |
| arm-none-eabi-gcc: command not found | ARM GCC installation and PATH. |
| undefined reference | Required implementation is listed in a CMake target and linked; symbol spelling matches. |
| Header not found | Include paths and case-sensitive Linux filenames. |
| Wrong compiler or stale configuration | make clean followed by make build. |
| ELF timestamp unchanged | Incremental build may have found no modified sources. |
| Linker script not found | Active Flash script path and correct repository root. |
| ST-LINK not detected | USB passthrough, lsusb and st-info --probe. |
| ST-LINK target unknown | Close competing debug sessions and reconnect/probe the board. |

The build currently contains no automated test targets or test framework.
A future pytest hardware suite can be added independently.
