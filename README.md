# STM32 LED Control State Machine

![Animated FSM demonstration: PA0 button presses cycle through four PD12 LED modes](Docs/Assets/fsm-demo.gif)

*Illustrative FSM simulation created with ChatGPT assistance,
based on the project's actual behavior.*

[![Windows CI](https://img.shields.io/badge/Windows%20CI-View%20workflow%20runs-blue?logo=githubactions)](https://github.com/ingDin/stm32-state-machine/actions/workflows/tests.yml)
[![Language](https://img.shields.io/badge/Language-C-blue)](App/)
[![Target](https://img.shields.io/badge/Target-STM32F407VG-green)](Core/)
[![License](https://img.shields.io/badge/License-MIT-yellow)](LICENSE)

## About the project

This is an experimental, learning-oriented embedded C project. I wanted to implement a finite state machine (FSM), understand how its application logic interacts with microcontroller peripherals, and learn how to test the software independently of the hardware.

I experimented with different STM32 development boards and initially used STM32CubeMX to generate the firmware infrastructure. The generated architecture provided a useful starting point, but it introduced more layers than I needed for this experiment. To make the code easier to understand and gain hands-on experience with the hardware, I decided to start again from scratch with bare-metal GPIO drivers, accessing the peripheral registers directly. I also implemented the SysTick time base and user button interrupt configuration at register level. STM32CubeIDE is still used to build, program and debug the firmware.

The current implementation targets the **STM32F407G-DISC1** board (STM32F407VG), using its PA0 user button and PD12 LED.

## What is an FSM?

A finite state machine is a model of a system with a finite set of states and rules describing how it moves between them. The system has one active state at a time; an event may trigger a transition to another state if its conditions (guards) are satisfied. Actions define what the system does while in a state or when entering or leaving it.

In this project, each debounced button press changes the LED mode. A button release does not change the FSM state.

```mermaid
stateDiagram-v2
    [*] --> OFF
    OFF --> ON : Press
    ON --> BLINK_SLOW : Press
    BLINK_SLOW --> BLINK_FAST : Press
    BLINK_FAST --> OFF : Press
```

| State | LED behavior |
| --- | --- |
| OFF | Off |
| ON | On |
| BLINK_SLOW | Toggles every 1000 ms |
| BLINK_FAST | Toggles every 200 ms |

The FSM uses a transition table, guards and entry, exit and state actions. Blinking is non-blocking. State changes are also reported over an experimental, RAM-based CAN loopback interface, not a physical CAN bus.

## Repository structure

| Path | Purpose |
| --- | --- |
| [App/](App/) | FSM, button debouncing, LED timing, application coordination and CAN interface |
| [Core/](Core/), [Startup/](Startup/) | Target initialization, register definitions, interrupt entry point and startup code |
| [Drivers/](Drivers/) | Bare-metal GPIO, SysTick and user button drivers |
| [Tests/](Tests/) | Unity component tests (including the bundled Unity framework), pytest integration tests and shared hardware test doubles |
| [.github/workflows/](.github/workflows/) | Windows CI |
| [Docs/](Docs/) | Project documentation |
| [CMakeLists.txt](CMakeLists.txt), [run_tests.py](run_tests.py) | Host test build configuration and Windows test automation |

## Documentation

- [Components and firmware architecture](Docs/components.md) – responsibilities, data flow, drivers and FSM behavior.
- [Testing strategy and test cases](Docs/testing.md) – Unity, pytest, state transition testing and the current test inventory.
- [CMake build configuration](Docs/cmake.md) – how the host executables, shared library, test registration and coverage targets are generated.
- [Running the tests](Docs/run-tests.md) – local prerequisites, Windows and Linux commands, and CI.

## Build and verification

For the target firmware, import the existing project into STM32CubeIDE, select the Debug configuration and build with the Arm GCC toolchain. Connect the STM32 board to program and debug it. The root CMake project is for host-based tests, not for flashing the firmware.

The host test infrastructure was originally designed for **Windows**, using MinGW GCC, CMake/CTest and Python. Once the dependencies are installed, run the current Windows automation from the repository root:

```powershell
python run_tests.py
```

The script recreates the local `build/` directory, builds the tests, runs CTest and generates coverage. See [running the tests](Docs/run-tests.md) for the required tools and the manual Linux workflow.

There are 18 Unity component test functions and 8 pytest software integration tests. They exercise the application logic using simulated input and time, without requiring an STM32 board. They do not establish correctness of the physical peripherals.

## Future development

The project remains a host-tested experimental baseline, not a production-ready firmware. Planned work includes:

- Migrating the development and test workflow from Windows to Linux as the primary environment. A manual native Linux test workflow already exists, but the automation and CI have not yet been migrated.
- Replacing the Windows-specific `run_tests.py` orchestration script with a Makefile in a future version.
- Refining the firmware structure and drivers, and extending automated testing to the physical STM32 target.

## License

[MIT](LICENSE)
