# CMake build configuration

[Back to README](../README.md)

CMake configures the **host test build**. It generates build files for the C compiler and registers tests with CTest. The STM32 firmware itself is built separately using STM32CubeIDE and the Arm GCC toolchain.

## Build structure

```mermaid
flowchart TD
    ROOT["Root CMakeLists.txt (control_led)"] --> UNIT["Tests/Unit/CMakeLists.txt"]
    ROOT --> INT["Tests/Integration/CMakeLists.txt"]
    UNIT --> DISCOVER["extract_tests.py"]
    DISCOVER --> EXE["One executable per Unity test"]
    INT --> LIB["stm32_sm shared library"]
    INT --> COLLECT["pytest --collect-only -q"]
    COLLECT --> CT["CTest registration"]
    EXE --> CT
```

| CMake file | Responsibility |
| --- | --- |
| [Root](../CMakeLists.txt) | Requires CMake 3.22, declares the C project, enables CTest and adds the two test subprojects. |
| [Unit](../Tests/Unit/CMakeLists.txt) | Discovers C tests, builds individual executables using the bundled Unity framework, registers them with CTest and configures optional coverage. |
| [Integration](../Tests/Integration/CMakeLists.txt) | Builds a shared C library, discovers pytest functions and registers them with CTest. |

The two test directories can also be configured independently. Both compile the application sources directly using `TEST=1` and link the appropriate test doubles instead of the production HAL and guard implementations.

## Unity component build

At configuration time, `extract_tests.py` uses Python to scan `Tests/Unit/Src/*.c` for `void test_...` functions and removes the `_parameterized` suffix from their names.

CMake creates an executable for each discovered name, compiles the [Unity framework](../Tests/Unit/Unity/), C test sources, application modules and fakes, and registers the executable using `add_test()`. At runtime, [test_runner.c](../Tests/Unit/test_runner.c) selects the registered Unity function by the executable's exact basename (ignoring the Windows `.exe` suffix). If no matching test function is registered in the runner, the executable returns an error code to prevent CTest from reporting a false positive.

When adding a Unity test, add its implementation, declaration and runner entry, then reconfigure CMake so the new executable is generated. Configuration fails if discovery cannot run or finds no tests.

## Integration build

The `stm32_sm` shared library contains the real application modules and the button, HAL and guard fakes, compiled with `TEST=1`. Python loads it using `ctypes` in the pytest fixtures.

- Windows / MinGW: the DLL is generated in `Tests/Integration/lib/` and the fixture defaults to `libstm32_sm.dll`.
- Linux: a native `libstm32_sm.so` is generated in the corresponding build directory. Set `LIB_STM32_PATH` to select this library when calling pytest directly.

CMake invokes `pytest --collect-only -q` during configuration and registers each collected test separately with CTest. CTest sets `LIB_STM32_PATH` to the generated shared library for that configuration. Reconfigure after adding new Python tests. The `python` and `pytest` commands must be available on PATH when configuring the respective test project; discovery failures are reported as configuration errors.

The generated shared libraries are build artifacts and are not tracked in Git. Build the appropriate library before executing the integration tests.

## Test inventory and coverage

With the root configuration, the CMake files write a test inventory to `Test_results/TEST/test_list.txt`; for standalone test configurations, the paths are relative to that subproject's source directory.

Coverage is controlled by one option, declared in `Tests/Unit/CMakeLists.txt` and available with either the root or standalone unit configuration:

| Configuration | Behavior |
| --- | --- |
| `-DENABLE_COVERAGE=OFF` (default) | Build and run tests without coverage instrumentation or report targets. |
| `-DENABLE_COVERAGE=ON` | Instrument the Unity component executables with GNU coverage flags. If `gcovr` is available, expose the report targets. |

The integration shared library is not coverage-instrumented by this option. For non-GNU compilers, the coverage option warns and leaves the component tests uninstrumented.

When coverage is enabled with GNU C and `gcovr` is installed, the available targets are:

| Target | Output |
| --- | --- |
| `coverage_clean` | Recreates the coverage report directory. |
| `coverage_xml` | `Test_results/COVERAGE/coverage.xml` |
| `coverage_html` | `Test_results/COVERAGE/html/index.html` and detail pages |
| `coverage` | Generates both XML and HTML reports. |

For a standalone unit configuration, the reports are under `Tests/Unit/Test_results/COVERAGE/`. The reports use the repository as the source root, so application sources are included, and scan only the current unit build directory, excluding the integration test directories.

Both `run_tests.py` and Windows CI explicitly set `ENABLE_COVERAGE=ON` and use the CMake `coverage` target. CMake is the single source of coverage configuration. See [running the tests](run-tests.md) for the automated and manual commands.
