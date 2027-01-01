# Running the tests

[Back to README](../README.md)

The test workflow was originally developed for Windows with MSYS2/MinGW. The current Python automation script and CI are Windows-oriented; the native host tests can also be built manually on Linux.

Run the commands below from the repository root.

## Windows: current automated workflow

Prerequisites:

- CMake 3.22 or later, MinGW-w64 GCC and `mingw32-make` (e.g. MSYS2).
- Python with an architecture compatible with the generated DLL.
- GCC, CMake, CTest, `mingw32-make`, Python, pytest, gcov and gcovr available on PATH.

Install the Python dependencies:

```powershell
python -m pip install pytest gcovr
```

Run the existing [run_tests.py](../run_tests.py):

```powershell
python run_tests.py
```

The script performs the following steps:

1. Deletes and recreates the local `build/` directory.
2. Configures the root CMake project using MinGW Makefiles with `-DENABLE_COVERAGE=ON`.
3. Builds the Unity executables and the integration DLL using `mingw32-make`.
4. Runs all registered tests with CTest.
5. Builds the `coverage` target to generate XML and HTML reports.

The compiler path is hard-coded as `C:/msys64/mingw64/bin/gcc.exe`. Adjust it in the script if GCC is installed elsewhere. CTest selects the newly built DLL automatically; when running pytest directly, set `LIB_STM32_PATH` to the correct library. The DLL is generated during the build and is no longer tracked in Git.

After building, list or rerun the registered tests without rebuilding:

```powershell
ctest --test-dir build -N
ctest --test-dir build --output-on-failure
```

Run only the Python integration suite, explicitly pointing at the freshly built DLL:

```powershell
$env:LIB_STM32_PATH = (Resolve-Path .\Tests\Integration\lib\libstm32_sm.dll).Path
python -m pytest -vv Tests/Integration/tests
```

## Linux: current manual workflow

The Python automation script is not portable to Linux as written. The same test sources can be built using the existing CMake subprojects. On Ubuntu, install native GCC, Make, CMake, Python and pytest if missing:

```bash
sudo apt install build-essential cmake python-is-python3 python3-pytest
```

The `python` command is required by the Unity discovery script. For coverage reports, install `gcovr` as well.

Build and run the component tests without coverage (the default):

```bash
cmake -S Tests/Unit -B build/unit -G "Unix Makefiles"
cmake --build build/unit -j
ctest --test-dir build/unit --output-on-failure
```

To build and execute the component tests with coverage instead, enable it explicitly and generate the report after executing CTest:

```bash
cmake -S Tests/Unit -B build/unit-coverage -G "Unix Makefiles" -DENABLE_COVERAGE=ON
cmake --build build/unit-coverage -j
ctest --test-dir build/unit-coverage --output-on-failure
cmake --build build/unit-coverage --target coverage
```

This requires GNU C and `gcovr`. The standalone coverage reports are written under `Tests/Unit/Test_results/COVERAGE/`.

Build the native C shared library and run the integration tests:

```bash
cmake -S Tests/Integration -B build/integration -G "Unix Makefiles"
cmake --build build/integration -j
LIB_STM32_PATH="$PWD/build/integration/libstm32_sm.so" \
  python3 -m pytest -vv Tests/Integration/tests
```

The environment variable selects the newly built Linux library rather than the Windows DLL path used by default. To run the registered integration tests via CTest instead, no manual path override is needed; CTest selects the library from the configured build:

```bash
ctest --test-dir build/integration --output-on-failure
```

The current source contains 18 Unity test functions and 8 pytest functions (26 registered tests when configured from the root with both discovery steps succeeding). Use the actual runner output to confirm discovery and execution.

## Reports and CI

For the root Windows build, the test inventory and coverage reports are written under `Test_results/`. See [CMake build configuration](cmake.md#test-inventory-and-coverage) for the available targets. Coverage is disabled by default for manual builds; enable it with `-DENABLE_COVERAGE=ON` when needed. The Windows automation script enables it explicitly and builds the CMake `coverage` target.

The [Windows GitHub Actions workflow](../.github/workflows/tests.yml) runs on pushes and pull requests in two jobs:

1. Build and execute the Unity component tests with `ENABLE_COVERAGE=ON`, generate reports using the CMake `coverage` target and upload the reports.
2. Build the Windows DLL from source after the component job completes and execute the pytest integration tests using its explicit path.

Review the [workflow history](https://github.com/ingDin/stm32-state-machine/actions/workflows/tests.yml) for CI results. Host execution does not validate the physical STM32 peripherals.

## Planned migration

A future version will migrate the main development and test workflow to Linux and introduce a dedicated Makefile in place of `run_tests.py` for test orchestration. The existing native Linux commands are a starting point for that migration. The Makefile and Linux-based CI are not implemented yet.
