# Components and firmware architecture

[Back to README](../README.md)

The firmware separates the application's behavior from most register-level hardware operations. The target starts the hardware drivers, then repeatedly runs the application. In a host test build, the same application modules work with simulated time, LED operations and button input.

## Architecture at a glance

```mermaid
flowchart TD
    MAIN["main()"] --> INIT["Initialize SysTick, GPIO and user button"]
    MAIN --> APP["app_init() / app_run()"]
    APP --> TICK["app_tick()"]
    TICK --> BUTTON["button_tick()"]
    TICK --> FSM["sm_tick()"]
    TICK --> RX["Drain received CAN frames"]
    IRQ["EXTI0_IRQHandler()"] --> FLAG["button_isr_handler(): set flag"]
    FLAG --> BUTTON
    BUTTON -->|"Debounced press / release callback"| EVENT["sm_handle_event()"]
    EVENT -->|"Transition table + guard"| FSM
    EVENT -->|"Transition frame"| CAN["CAN loopback"]
    CAN --> RX
    FSM --> LED["State action / LED timing"]
    LED --> HAL["hal_wrapper"]
    HAL --> GPIO["GPIO driver"]
    HAL --> TIME["SysTick driver"]
```

## Target and low-level components

| Component | Responsibility |
| --- | --- |
| [Core/Inc/stm32f4xx.h](../Core/Inc/stm32f4xx.h) | Defines memory-mapped addresses for RCC, GPIO, SYSCFG, EXTI, NVIC and SysTick registers. |
| [Core/Src/main.c](../Core/Src/main.c) | Initializes time, GPIO and user-button drivers, calls `app_init()`, then enters `app_run()`. |
| [Core/Src/stm32f4xx_it.c](../Core/Src/stm32f4xx_it.c) | Clears the EXTI0 pending interrupt and notifies the button module. |
| [Startup/](../Startup/) and linker scripts | Startup code, interrupt vector table and STM32 memory layout. |
| [Drivers/GPIO](../Drivers/GPIO/) | Enables GPIOD, configures PD12 as an output and writes/toggles its output bit. |
| [Drivers/Time](../Drivers/Time/) | Configures SysTick for a nominal 1 ms interrupt (assuming a 16 MHz CPU clock), increments the tick counter and exposes `get_tick_count()`. |
| [Drivers/UserButton](../Drivers/UserButton/) | Configures PA0 as input, maps it to EXTI0 through SYSCFG, enables both edge triggers and configures the interrupt in NVIC. |

The custom drivers access the registers directly; they do not depend on the STM32Cube HAL library. The current hardware configuration is specific to STM32F407VG: PA0 is the active-high button input and PD12 is the LED output.

## Application components

| Component | Responsibility and main interfaces |
| --- | --- |
| [app.c](../App/Src/app.c) | Coordinates the system. `app_init()` initializes CAN, the button and FSM, and registers the event callback. `app_tick()` processes the button, ticks the FSM, then drains the CAN receive buffer. |
| [button.c](../App/Src/button.c) | Tracks raw and stable button levels, debounces changes and emits `EVENT_BTN_PRESS` / `EVENT_BTN_RELEASE`. Exposes `button_tick()`, `button_is_pressed()` and callback registration. |
| [state_machine.c](../App/Src/state_machine.c) | Stores the active state, evaluates transitions and guards, calls entry/exit/state actions and reports each state change through CAN. |
| [guards.c](../App/Src/guards.c) | Supplies `tguard()`, which returns true in the firmware. Guards provide a place to add transition conditions in the future. |
| [led.c](../App/Src/led.c) | Handles non-blocking LED timing. `led_init()` sets the period and reference tick; `led_tick()` toggles the output when the interval expires. |
| [hal_wrapper.c](../App/Src/hal_wrapper.c) | Project-specific hardware abstraction exposing `hal_get_tick()`, `hal_write_led()` and `hal_toggle_led()`. Forwards them to the custom drivers. It is not STM32Cube HAL. |
| [can_if.h](../App/Inc/can_if.h) | Defines the CAN frame structure and the backend API: `init`, `send`, `receive`. |
| [can_loopback.c](../App/Src/can_loopback.c) | Implements that API using a RAM ring buffer. Both the STM32 firmware and the host-based tests use the same software CAN loopback implementation, without requiring a physical CAN bus. |

### From a button press to an LED action

1. A rising or falling edge on PA0 triggers EXTI0. The interrupt handler clears the pending bit and sets the button event flag.
2. On the next application tick, `button_tick()` consumes the flag and samples PA0.
3. Three consecutive calls to `button_tick()` with a raw level different from the stable state confirm the change. Returning to the stable level resets the debounce counter.
4. The button invokes the registered callback, `sm_handle_event()`, which evaluates the event against the transition table.
5. The FSM's state action executes during `sm_tick()`. It writes a constant LED level in OFF/ON or calls `led_tick()` in the blinking states.

Debouncing is based on **three application ticks**, not three milliseconds: the main loop has no fixed scheduling interval.

### FSM behavior

The initial state is `STATE_OFF`. The table defines transitions using the current state, event, guard and destination. The state names and events are declared in [state_machine.h](../App/Inc/state_machine.h).

| Current state | Event | Guard | Next state |
| --- | --- | --- | --- |
| `STATE_OFF` | `EVENT_BTN_PRESS` | true | `STATE_ON` |
| `STATE_ON` | `EVENT_BTN_PRESS` | true | `STATE_BLINK_SLOW` |
| `STATE_BLINK_SLOW` | `EVENT_BTN_PRESS` | true | `STATE_BLINK_FAST` |
| `STATE_BLINK_FAST` | `EVENT_BTN_PRESS` | true | `STATE_OFF` |
| Any | Press with guard false, release or timeout | — | Unchanged |

A successful transition sends a CAN frame, runs the exit action (currently a no-op), updates the active state and runs the entry action. Every entry action resets the FSM counter and the LED timing reference.

The blink action uses elapsed milliseconds from `hal_get_tick()` (1000 ms for slow, 200 ms for fast). The counter exposed by `sm_get_timer()` increments once per `sm_tick()`; it measures iterations, not elapsed milliseconds.

### CAN transition reporting

For each successful transition, the FSM attempts to send a frame with identifier `0x100`, DLC `2`, and the previous and new state values in bytes 0 and 1. For example, OFF → ON produces payload `00 01`.

The loopback stores frames in memory and returns them through `receive()`. The application drains them without additional processing. No physical CAN peripheral or bus communication is implemented.

## Host versus target

The host targets compile the application modules with `TEST=1`. The real HAL wrapper and guard are replaced by test doubles, and the button module accepts injected raw levels instead of reading GPIOA. The STM32 startup, interrupt configuration and peripheral drivers are not built into the host tests.

See [testing strategy and test cases](testing.md) for how the application is exercised.
