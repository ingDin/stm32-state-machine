cmake_minimum_required(VERSION 3.16)

project(UnitTests C)

enable_testing()

option(ENABLE_COVERAGE "Enable GNU coverage instrumentation and reporting" OFF)

add_compile_options(-g)
add_compile_definitions(TEST=1)

if(ENABLE_COVERAGE)
    if(CMAKE_C_COMPILER_ID STREQUAL "GNU")
        add_compile_options(--coverage)
        add_link_options(--coverage)
    else()
        message(WARNING "Coverage requires GNU C; coverage will be disabled.")
    endif()
endif()

set(UNITY_DIR "${CMAKE_CURRENT_SOURCE_DIR}/Unity")

execute_process(
    COMMAND python ${CMAKE_CURRENT_SOURCE_DIR}/extract_tests.py
        ${CMAKE_CURRENT_SOURCE_DIR}/Src
    OUTPUT_VARIABLE UNITY_TEST_LIST
    RESULT_VARIABLE UNITY_DISCOVERY_RESULT
    OUTPUT_STRIP_TRAILING_WHITESPACE
)

if(NOT UNITY_DISCOVERY_RESULT STREQUAL "0" OR UNITY_TEST_LIST STREQUAL "")
    message(FATAL_ERROR "Unity test discovery failed or found no tests: ${UNITY_DISCOVERY_RESULT}")
endif()

string(REPLACE "\r" "" UNITY_TEST_LIST "${UNITY_TEST_LIST}")
string(REPLACE "\n" ";" UNITY_TEST_LIST "${UNITY_TEST_LIST}")

file(GLOB UNITY_SRC "${UNITY_DIR}/Src/*.c")
file(GLOB UNIT_SRC "${CMAKE_CURRENT_SOURCE_DIR}/Src/*.c")
file(GLOB FAKES_SRC "${CMAKE_CURRENT_SOURCE_DIR}/../Fakes/Src/*.c")

foreach(EXE_NAME IN LISTS UNITY_TEST_LIST)
    add_executable(${EXE_NAME}
        ${UNITY_SRC}
        ${UNIT_SRC}
        ${FAKES_SRC}
        ${CMAKE_CURRENT_SOURCE_DIR}/test_runner.c
        ${CMAKE_CURRENT_SOURCE_DIR}/../../App/Src/state_machine.c
        ${CMAKE_CURRENT_SOURCE_DIR}/../../App/Src/button.c
        ${CMAKE_CURRENT_SOURCE_DIR}/../../App/Src/led.c
        ${CMAKE_CURRENT_SOURCE_DIR}/../../App/Src/app.c
        ${CMAKE_CURRENT_SOURCE_DIR}/../../App/Src/can_loopback.c
    )

    target_include_directories(${EXE_NAME} PRIVATE
        ${UNITY_DIR}/Inc
        ${CMAKE_CURRENT_SOURCE_DIR}/Inc
        ${CMAKE_CURRENT_SOURCE_DIR}/../Fakes/Inc
        ${CMAKE_CURRENT_SOURCE_DIR}/../../App/Inc
    )

    add_test(NAME ${EXE_NAME} COMMAND ${EXE_NAME})
endforeach()

file(MAKE_DIRECTORY "${CMAKE_SOURCE_DIR}/Test_results/TEST")
file(WRITE "${CMAKE_SOURCE_DIR}/Test_results/TEST/test_list.txt" "Unit tests found:\n")

foreach(TEST_NAME IN LISTS UNITY_TEST_LIST)
    file(APPEND "${CMAKE_SOURCE_DIR}/Test_results/TEST/test_list.txt" "- ${TEST_NAME}\n")
endforeach()

# Coverage is optional and applies only to GNU component tests.
if(NOT ENABLE_COVERAGE OR NOT CMAKE_C_COMPILER_ID STREQUAL "GNU")
    return()
endif()

find_program(GCOVR gcovr)

if(NOT GCOVR)
    message(WARNING "gcovr not found, coverage report targets will be disabled.")
    return()
endif()

# Use the repository root even when configuring Tests/Unit independently,
# so application sources outside the unit-test folder are included.
get_filename_component(REPOSITORY_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
set(COVERAGE_DIR "${CMAKE_SOURCE_DIR}/Test_results/COVERAGE")
set(COVERAGE_HTML "${COVERAGE_DIR}/html")

add_custom_target(coverage_clean
    COMMAND ${CMAKE_COMMAND} -E rm -rf "${COVERAGE_DIR}"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${COVERAGE_HTML}"
    VERBATIM
)

set(GCOVR_ARGS
    -r "${REPOSITORY_ROOT}"
    --object-directory "${CMAKE_CURRENT_BINARY_DIR}"
    --exclude "${REPOSITORY_ROOT}/Tests/Integration"
    --exclude "${REPOSITORY_ROOT}/Tests/Integration/*"
    --exclude "${CMAKE_BINARY_DIR}/Tests/Integration"
    --exclude "${CMAKE_BINARY_DIR}/Tests/Integration/*"
    --gcov-ignore-errors=no_working_dir_found
)

add_custom_target(coverage_xml
    DEPENDS coverage_clean
    COMMAND ${GCOVR} ${GCOVR_ARGS}
        --xml-pretty -o "${COVERAGE_DIR}/coverage.xml" "${CMAKE_CURRENT_BINARY_DIR}"
    VERBATIM
)

add_custom_target(coverage_html
    DEPENDS coverage_clean
    COMMAND ${GCOVR} ${GCOVR_ARGS}
        --html --html-details -o "${COVERAGE_HTML}/index.html" "${CMAKE_CURRENT_BINARY_DIR}"
    VERBATIM
)

add_custom_target(coverage DEPENDS coverage_xml coverage_html)
