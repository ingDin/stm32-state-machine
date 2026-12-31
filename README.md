# STM32 LED Control State Machine

[![Windows CI](https://img.shields.io/badge/Windows%20CI-View%20workflow%20runs-blue?logo=githubactions)](https://github.com/ingDin/stm32-state-machine/actions/workflows/tests.yml)
[![Language](https://img.shields.io/badge/Language-C-blue)](App/)
[![Target](https://img.shields.io/badge/Target-STM32F407VG-green)](Core/)
[![License](https://img.shields.io/badge/License-MIT-yellow)](LICENSE)

Register-level drivers · Event-driven firmware · Table-driven FSM · Unity and pytest

## Project overview

This project implements a button-controlled LED application for the STM32F407G-DISC1 development board. Its main purpose is to explore embedded software development and verification, using a finite state machine (FSM) as a practical application.

The project initially used STM32CubeMX-generated infrastructure. It subsequently moved toward custom, register-level drivers to develop a better understanding of microcontroller peripherals, interrupts, timing and the relationship between hardware and application software. STM32CubeIDE is retained for building and debugging the target firmware.

Alongside the firmware, a Windows-based test infrastructure was developed using Unity for component tests and Python/pytest for software integration tests. Both test suites can also be run natively on Ubuntu using GCC and a Linux shared library. The application is also built as a shared library, allowing Python tests to exercise C code without a connected development board.

This version is the **host-based testing baseline**, preceding the firmware reorganization and the development of an on-target test framework.

## Features

- Custom GPIO, SysTick and user-button/EXTI drivers using memory-mapped registers.
- Interrupt-driven button input with deferred event processing and software debouncing.
- Table-driven FSM with transition guards and entry, exit and state actions.
- Four LED modes with non-blocking blink timing.
- CAN interface abstraction and an in-memory loopback backend for reporting state transitions.
- Component tests using Unity and parameterized C test cases.
- Python integration tests using pytest, ctypes and a shared C library.
- CMake, CTest, coverage reporting and Windows CI with GitHub Actions.
- Native Ubuntu execution of both host-based test suites.

## Target hardware

| Resource | Configuration | Purpose |
| --- | --- | --- |
| Board | STM32F407G-DISC1 | Target development board |
| MCU | STM32F407VG (Arm Cortex-M4) | Firmware execution |
| User button | PA0 / EXTI0 | Active-high input; rising and falling edge interrupts |
| User LED | PD12 | LED output |
| NVIC | EXTI0 interrupt | Dispatch external button interrupts |
| SysTick | 1 ms reload, assuming a 16 MHz CPU clock | Millisecond time base for LED timing |

The drivers configure RCC, GPIO, SYSCFG, EXTI, NVIC and SysTick through the register definitions in [Core/Inc/stm32f4xx.h](Core/Inc/stm32f4xx.h).

## Firmware architecture

```mermaid
flowchart TD
    MAIN["main()"] --> INIT["time_init / gpio_init / user_button_init"]
    MAIN --> APP["app_init / app_run"]
    APP --> TICK["app_tick()"]
    TICK --> BTN["button_tick()"]
    TICK --> FSM["sm_tick()"]
    TICK --> RX["Poll CAN receive"]
    EXTI["EXTI0_IRQHandler()"] --> FLAG["button_isr_handler(): set event flag"]
    FLAG --> BTN
    BTN --> EVENT["Press / release callback"]
    EVENT --> HANDLE["sm_handle_event()"]
    HANDLE --> GUARD["Transition table + tguard()"]
    GUARD --> CAN["CAN loopback: transition frame"]
    FSM --> LED["LED state action / led_tick()"]
    LED --> HAL["hal_wrapper"]
    HAL --> GPIO["GPIO driver"]
    HAL --> TIME["SysTick driver"]
    CAN --> RX
```

The diagram shows the main runtime relationships. The button interrupt handler does not execute the FSM; it clears the EXTI pending flag and notifies the button module. The main loop processes the pending input, dispatches events through the registered callback, executes the active state action and drains the CAN receive buffer.

### Application modules

| Module | Responsibility |
| --- | --- |
| [app](App/Src/app.c) | Initializes CAN, button and FSM; registers the FSM event callback; coordinates execution through `app_tick()`. |
| [button](App/Src/button.c) | Tracks raw and stable input levels, filters changes and emits press/release events. |
| [state_machine](App/Src/state_machine.c) | Evaluates transitions, executes entry/exit/state actions, tracks the state counter and reports transitions via CAN. |
| [led](App/Src/led.c) | Maintains LED timing using elapsed milliseconds and toggles the output when the configured interval expires. |
| [guards](App/Src/guards.c) | Implements the production transition guard `tguard()`, which currently returns true. |
| [hal_wrapper](App/Src/hal_wrapper.c) | Exposes LED write/toggle and millisecond tick functions backed by the custom drivers. |
| [can_if](App/Inc/can_if.h) | Defines CAN frame data and the backend interface: `init`, `send` and `receive`. |
| [can_loopback](App/Src/can_loopback.c) | Implements a RAM-based ring buffer for sending and receiving CAN frames. |

The HAL wrapper is a project-specific interface, not the STM32Cube HAL library. The button module reads the GPIO input register in the target build; this hardware access is bypassed in test mode.

### Custom peripheral drivers

| Driver | Functionality |
| --- | --- |
| [GPIO](Drivers/GPIO/) | Enables GPIOD, configures PD12 as an output and writes or toggles the LED. |
| [Time](Drivers/Time/) | Configures SysTick, maintains a millisecond counter and provides tick access. A blocking delay helper exists but is not used for FSM blinking. |
| [UserButton](Drivers/UserButton/) | Configures PA0, maps EXTI0 through SYSCFG, enables both edge triggers and configures the NVIC interrupt line. |

### Button event processing

1. A rising or falling edge on PA0 generates an EXTI0 interrupt.
2. `EXTI0_IRQHandler()` clears the pending bit and calls `button_isr_handler()`, which sets an event flag.
3. `button_tick()` consumes the flag and samples PA0 in the main loop.
4. A changed raw level must persist across three calls to `button_tick()` before the stable state is updated.
5. The module emits `EVENT_BTN_PRESS` or `EVENT_BTN_RELEASE` through the registered callback.

The debounce threshold is expressed in **application ticks**, not milliseconds. Since the main loop is not scheduled at a fixed interval, this baseline does not provide a fixed real-time debounce duration.

## Finite state machine

```mermaid
stateDiagram-v2
    [*] --> OFF
    OFF --> ON : EVENT_BTN_PRESS
    ON --> BLINK_SLOW : EVENT_BTN_PRESS
    BLINK_SLOW --> BLINK_FAST : EVENT_BTN_PRESS
    BLINK_FAST --> OFF : EVENT_BTN_PRESS
```

| State | LED behavior |
| --- | --- |
| `STATE_OFF` | LED off |
| `STATE_ON` | LED on |
| `STATE_BLINK_SLOW` | Toggle every 1000 ms |
| `STATE_BLINK_FAST` | Toggle every 200 ms |

Each transition is described by the current state, triggering event, guard and destination state. All four transitions use `tguard()`, which currently allows transitions in the firmware; tests can substitute a configurable guard. Release events and the reserved timeout event do not trigger transitions in the current table.

On a successful transition, the FSM sends a transition frame, executes the exit action, updates the current state and executes the entry action. Entry actions reset the internal state counter and the LED timing reference.

LED blink intervals are based on the millisecond tick returned by `hal_get_tick()`. The separate FSM counter returned by `sm_get_timer()` increments on each call to `sm_tick()`; it is not an elapsed-time value.

### CAN transition reporting

Each successful transition produces a frame through the abstract CAN interface:

| Field | Value |
| --- | --- |
| CAN identifier | `0x100` |
| DLC | `2` |
| Data byte 0 | Previous state |
| Data byte 1 | New state |

For example, the transition from OFF to ON produces data bytes `00 01`.

The selected backend is `CAN_LOOPBACK` in both the target application and host test builds. It stores frames in RAM and returns them through the receive interface. The application currently drains received frames without further processing. This is a software loopback implementation, **not a physical CAN peripheral driver or a CAN-bus communication demonstration**.

## Repository layout

```text
stm32-state-machine/
├── App/
│   ├── Inc/                        # Application interfaces
│   ├── Src/                        # FSM, button, LED, HAL and CAN logic
│   └── CMakeLists.txt
├── Core/
│   ├── Inc/                        # MCU register definitions
│   └── Src/                        # main, interrupt handlers, system stubs
├── Drivers/
│   ├── GPIO/
│   ├── Time/
│   └── UserButton/
├── Startup/                        # Cortex-M startup and vector table
├── Tests/
│   ├── Fakes/                      # Host-side test doubles
│   ├── Unit/
│   │   ├── Inc/
│   │   ├── Src/                    # C component tests
│   │   ├── extract_tests.py
│   │   ├── test_runner.c
│   │   └── CMakeLists.txt
│   ├── Integration/
│   │   ├── lib/                    # Windows shared library
│   │   ├── tests/                  # pytest test cases and fixtures
│   │   └── CMakeLists.txt
│   ├── Unity/                      # Bundled Unity sources
│   └── docs/                       # Test strategy, plan and specifications
├── .github/workflows/tests.yml     # Windows CI
├── .project / .cproject            # STM32CubeIDE metadata
├── STM32F407VGTX_FLASH.ld
├── STM32F407VGTX_RAM.ld
├── CMakeLists.txt                  # Host test configuration
├── run_tests.py                    # Local test automation
├── LICENSE
└── README.md
```

## Verification strategy

The project uses a test-driven development (TDD) approach and separates verification into two host-based levels.

| Level | Framework | Scope |
| --- | --- | --- |
| Component testing | Unity / C | FSM, button logic, LED timing, application coordination and CAN loopback |
| Software integration testing | pytest / ctypes | Interactions between the compiled C modules, state progression, LED timing and CAN transition frames |

Both test levels use application code built with `TEST=1`. Low-level hardware access is replaced or bypassed using test doubles:

- `fake_hal`: simulated millisecond time and LED toggle count.
- `fake_button_isr`: injected button level and event flag.
- `fake_tguard`: controllable transition guard.
- `fake_fsm`: event recording for callback-oriented component tests.

The fake HAL does not track physical LED output levels; its LED write function is a no-op. The host tests therefore verify logic and simulated timing, rather than actual GPIO behavior.

### Component tests (Unity)

The [component suite](Tests/Unit/Src/) contains parameterized scenarios for:

- All FSM states and transitions, guard acceptance/rejection and events without a transition.
- Slow and fast blink timing boundaries and resets of the state counter.
- Stable button press/release, debounce sequences and pressed-state reporting.
- LED initialization and elapsed-time-driven toggling.
- Application initialization and button event processing.
- Software CAN loopback frame integrity (identifier, DLC and payload).

`extract_tests.py` discovers C functions with a `void test_...` signature. CMake creates individual executables, and `test_runner.c` dispatches each executable to its corresponding Unity function. CTest runs the registered executables.

The suite registers 18 Unity test functions, including the blink-interval test and the CAN loopback test wrapper. An unrecognized executable name now returns a non-zero status so CTest cannot report a successful result when no Unity test has been executed. Parameterized functions exercise several test vectors within a single registered test.

### Integration tests (pytest)

The [integration suite](Tests/Integration/tests/) compiles the application modules and test doubles into a shared C library named `stm32_sm`. Python loads the compiled library through `ctypes` and controls the C application directly. The original host setup uses a Windows DLL; the Linux build produces a native `.so` shared library and uses the same pytest fixtures.

```mermaid
flowchart TD
    PY["pytest test cases"] --> CT["ctypes fixtures"]
    CT --> DLL["Shared C library (TEST=1)"]
    DLL --> APP["app / button / FSM / LED / CAN"]
    APP --> FAKE["Fake tick, button events and transition guard"]
    APP --> LOOP["RAM-based CAN loopback"]
    FAKE --> ASSERT["Python assertions"]
    LOOP --> ASSERT
```

There are eight pytest test functions covering:

- First, second, third and fourth button presses through the full FSM cycle.
- Slow and fast LED toggle intervals using simulated time.
- Incrementing the internal FSM state counter.
- CAN frame identifier, DLC and payload for an OFF-to-ON transition.

Tests typically initialize the C application, inject raw button input, advance the main-loop logic or simulated clock and assert the resulting state or toggle count. The CAN test reads the loopback frame before the application drains it.

### Host verification results

The following results were obtained during preparation of this baseline on Ubuntu using GCC 15.2.0 and Python 3.14.4:

| Suite | Executed | Passed |
| --- | ---: | ---: |
| Unity component test functions | 18 | 18 |
| pytest software integration tests | 8 | 8 |

Each registered Unity function reports an executed test, including the CAN loopback test and the previously unregistered blink-interval test. Counts do not include the individual parameterized vectors within each Unity function.

These are host-side results, not evidence of physical STM32 validation. The updated Windows CI workflow must be verified separately through GitHub Actions.

### Test documentation

- [Test strategy](Tests/docs/TEST_STRATEGY.md)
- [Test plan](Tests/docs/TEST_PLAN.md)
- Component test specifications: [app](Tests/docs/TEST_SPEC_APP.md), [button](Tests/docs/TEST_SPEC_BUTTON.md), [LED](Tests/docs/TEST_SPEC_LED.md), [state machine](Tests/docs/TEST_SPEC_STATE_MACHINE.md)

## Build and run

### Target firmware (STM32CubeIDE)

Clone the repository:

```bash
git clone https://github.com/ingDin/stm32-state-machine.git
cd stm32-state-machine
```

Import the existing project into STM32CubeIDE using the supplied project metadata. Select the **Debug** configuration, which includes the application, core and custom driver include paths. Build using the IDE's Arm GCC toolchain. Connect the development board and use the IDE's programming/debugging functionality for target validation.

The root CMake configuration is intended for host tests, not for building or flashing the STM32 firmware.

### Local host-based tests (Windows)

Prerequisites:

- CMake 3.22 or later.
- MSYS2 with MinGW-w64 GCC and `mingw32-make`.
- Python with `pytest` and `gcovr` installed.
- GCC, `mingw32-make`, CMake, Python, pytest, gcov and gcovr available to the Windows terminal.

Install the Python dependencies:

```powershell
python -m pip install pytest gcovr
```

Run the complete local automation from the repository root:

```powershell
python run_tests.py
```

The script recreates the `build/` directory, configures CMake using MinGW Makefiles and GCC, builds the C test executables and shared library, runs registered tests with CTest and invokes the coverage target.

The compiler path is currently hard-coded in `run_tests.py`:

```text
C:/msys64/mingw64/bin/gcc.exe
```

Update this path if MinGW is installed elsewhere. Make sure that Python and the DLL use compatible architectures. The existing `build/` directory is deleted by the script.

To run the already-built CTest suite again:

```powershell
ctest --test-dir build --output-on-failure
```

To run the Python integration tests directly after building the library:

```powershell
python -m pytest -vv Tests/Integration/tests
```

The fixture defaults to `Tests/Integration/lib/libstm32_sm.dll`. The library is included in this baseline, but to verify the current source, build a fresh DLL and ensure pytest loads that output. If using a different generator, output location or DLL name, set `LIB_STM32_PATH` to the actual newly built library before running pytest. For example, in PowerShell, with the MinGW output:

```powershell
$env:LIB_STM32_PATH = (Resolve-Path .\Tests\Integration\lib\libstm32_sm.dll).Path
python -m pytest -vv Tests/Integration/tests
```

### Local host-based tests (Ubuntu)

The original `run_tests.py` script is specific to Windows. The same test sources can be built on Ubuntu using the existing CMake subprojects rather than modifying the script.

Install dependencies if needed:

```bash
sudo apt install build-essential cmake python-is-python3 python3-pytest
```

The `python-is-python3` package is needed if the `python` command is unavailable, because the Unity test discovery script is invoked as `python` by CMake. Install `gcovr` if coverage report generation is required.

Build and run the component suite from the repository root:

```bash
cmake -S Tests/Unit -B build/unit -G "Unix Makefiles"
cmake --build build/unit -j4
ctest --test-dir build/unit --verbose
```

The verbose output allows the individual Unity test counts to be checked as well as the CTest result.

Build the C library and execute the integration suite:

```bash
cmake -S Tests/Integration -B build/integration -G "Unix Makefiles"
cmake --build build/integration -j4
LIB_STM32_PATH="$PWD/build/integration/libstm32_sm.so" \
  python3 -m pytest -vv Tests/Integration/tests
```

The `LIB_STM32_PATH` override selects the newly built native Linux library instead of the bundled Windows DLL.

If source changes leave incompatible coverage data in the build directory (reported as a gcov checksum mismatch), remove the stale data and run the component suite again:

```bash
find build/unit -name '*.gcda' -delete
ctest --test-dir build/unit --verbose
```

### Test results and coverage

The root CMake configuration generates a test inventory in `Test_results/TEST/test_list.txt`. GNU builds use coverage instrumentation; the local `coverage` target uses gcovr to generate XML and detailed HTML reports under:

```text
Test_results/COVERAGE/coverage.xml
Test_results/COVERAGE/html/index.html
```

Coverage generation excludes the integration test directories. These reports help identify exercised and unexercised code; they do not establish hardware correctness.

### Continuous integration

The [Windows CI workflow](.github/workflows/tests.yml) is triggered by pushes and pull requests. It defines separate jobs for:

1. Unity component tests using MinGW GCC and CTest, with XML/HTML coverage artifacts.
2. Integration tests using MinGW GCC and CMake to build a fresh Windows DLL, after the component-test job. The job removes the existing DLL before building and explicitly sets `LIB_STM32_PATH` to the new DLL before running pytest.

The [Actions history](https://github.com/ingDin/stm32-state-machine/actions) provides the results of the Windows verification pipeline. Local Ubuntu results are documented above; Windows CI results should be checked independently for this baseline.

## Baseline limitations

This release preserves the existing software and test infrastructure, not a fully hardware-validated product.

- Host tests do not exercise physical GPIO, EXTI or SysTick register behavior, interrupt timing or actual bus communication.
- Button debounce is based on main-loop iterations rather than a fixed time interval.
- CAN is simulated through a RAM-based loopback; a hardware CAN backend is not implemented.
- The original local automation script is Windows-specific; native Ubuntu verification uses the separate CMake subprojects.
- The repository contains a prebuilt Windows DLL. Local pytest runs must select a freshly compiled library to verify the current source; the updated CI workflow explicitly selects the newly built DLL.

## Next development phase

The host-based testing baseline provides a reference point for the next stage of the project:

- Reorganize the firmware project structure and improve module boundaries.
- Refactor and correct the driver and application implementation.
- Redesign the verification infrastructure.
- Develop an on-target pytest framework that can drive tests and verify behavior on the physical STM32 board.
- Extend automated verification to hardware-dependent behavior.

The on-target framework is a planned development activity and is not included in this baseline.

## License

The repository is distributed under the MIT license. See [LICENSE](LICENSE).
