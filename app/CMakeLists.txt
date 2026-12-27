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
