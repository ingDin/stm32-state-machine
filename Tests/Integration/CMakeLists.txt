cmake_minimum_required(VERSION 3.16)
project(IntegrationTests C)

enable_testing()

# Build the application and hardware/guard fakes as the Python test library.
# Integration tests exercise the real FSM, not the unit-only event sink.
add_library(stm32_sm SHARED
    ../../App/Src/state_machine.c
    ../../App/Src/button.c
    ../../App/Src/led.c
    ../../App/Src/app.c
    ../../App/Src/can_loopback.c
    ../Fakes/Src/fake_button_isr.c
    ../Fakes/Src/fake_hal.c
    ../Fakes/Src/fake_tguard.c
)

target_compile_definitions(stm32_sm PRIVATE TEST=1)

target_include_directories(stm32_sm PRIVATE
    ../../App/Inc
    ../Fakes/Inc
)

# Preserve the Windows fixture's default path. No binary is tracked in Git.
if(WIN32)
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/lib")
    set_target_properties(stm32_sm PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/lib"
    )
endif()

execute_process(
    COMMAND pytest --collect-only -q
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    OUTPUT_VARIABLE PYTEST_RAW
    RESULT_VARIABLE PYTEST_DISCOVERY_RESULT
)

if(NOT PYTEST_DISCOVERY_RESULT STREQUAL "0")
    message(FATAL_ERROR "pytest test discovery failed: ${PYTEST_DISCOVERY_RESULT}")
endif()

string(REPLACE "\r" "" PYTEST_RAW "${PYTEST_RAW}")
string(REPLACE "\n" ";" PYTEST_LIST "${PYTEST_RAW}")

set(PYTEST_FILTERED "")
foreach(LINE IN LISTS PYTEST_LIST)
    if(LINE MATCHES ".*\\.py::.*")
        list(APPEND PYTEST_FILTERED "${LINE}")
    endif()
endforeach()

if(NOT PYTEST_FILTERED)
    message(FATAL_ERROR "pytest test discovery found no tests.")
endif()

# Write or append the inventory, depending on the configuration entry point.
set(TEST_LIST "${CMAKE_SOURCE_DIR}/Test_results/TEST/test_list.txt")
file(MAKE_DIRECTORY "${CMAKE_SOURCE_DIR}/Test_results/TEST")
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    file(WRITE "${TEST_LIST}" "Integration tests found:\n")
else()
    file(APPEND "${TEST_LIST}" "\nIntegration tests found:\n")
endif()

foreach(PYTEST_NAME IN LISTS PYTEST_FILTERED)
    string(REGEX REPLACE ".*::" "" PYTEST_SHORT "${PYTEST_NAME}")

    add_test(NAME "${PYTEST_SHORT}"
        COMMAND pytest -q "${PYTEST_NAME}"
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    )

    # CTest always loads the library produced by this build on either host.
    set_tests_properties("${PYTEST_SHORT}" PROPERTIES
        ENVIRONMENT "LIB_STM32_PATH=$<TARGET_FILE:stm32_sm>"
    )

    file(APPEND "${TEST_LIST}" "- ${PYTEST_SHORT}\n")
endforeach()
