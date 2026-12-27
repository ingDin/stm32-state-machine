cmake_minimum_required(VERSION 3.22)

project(control_led C ASM)

set(CMAKE_C_STANDARD 11)

set(MCU_FLAGS
    -mcpu=cortex-m4
    -mthumb
    -mfloat-abi=soft
)

add_subdirectory(app)

add_executable(control_led.elf
    core/src/main.c
    core/src/stm32f4xx_it.c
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

target_include_directories(control_led.elf PRIVATE
    app/inc
    core/inc
    drivers/gpio/inc
    drivers/time/inc
    drivers/user_button/inc
)

target_compile_options(control_led.elf PRIVATE
    ${MCU_FLAGS}
    -Wall
    -Wextra
    -ffunction-sections
    -fdata-sections
)

target_link_libraries(control_led.elf PRIVATE app_logic)

target_link_options(control_led.elf PRIVATE
    ${MCU_FLAGS}
    -T${CMAKE_SOURCE_DIR}/stm32f407vgtx_flash.ld
    -Wl,--gc-sections
    -Wl,-Map=${CMAKE_BINARY_DIR}/control_led.map
)

add_custom_command(TARGET control_led.elf POST_BUILD
    COMMAND ${CMAKE_OBJCOPY} -O binary
        $<TARGET_FILE:control_led.elf>
        ${CMAKE_BINARY_DIR}/control_led.bin

    COMMAND ${CMAKE_SIZE} $<TARGET_FILE:control_led.elf>
)
