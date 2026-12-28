# Firmware Components — Architecture and Responsibilities

This guide explains the current bare-metal STM32F407 firmware: what each
component owns, its interface and how data flows from the onboard USER button
to the green LED and software CAN backend.

## 1. System overview

| Hardware | Current use |
| --- | --- |
| PA0 (B1 USER) | Active-high digital input |
| PD12 (green LD4) | Digital output |
| Cortex-M4 SysTick | Nominal millisecond time base, assuming a 16 MHz CPU clock |
| ST-LINK / SWD | Programming and debugging |
| Flash / SRAM | Executable code and runtime data |

The project does not use STM32Cube HAL, an RTOS or an EXTI button interrupt.
SysTick still uses an interrupt; button sampling runs in the main loop.

```mermaid
flowchart TD
    START["Reset_Handler / startup"] --> MAIN["main"]
    MAIN --> APP["app_init / app_run"]
    T["Time driver: SysTick"] --> APP
    APP -->|"1 ms sampling"| BTN["Button module"]
    PA["PA0 input"] --> BTN
    BTN -->|"PRESS / RELEASE callback"| FSM["State machine"]
    G["Transition guard"] --> FSM
    APP -->|"Every loop iteration"| FSM
    FSM --> LED["LED logic"]
    LED --> HAL["HAL wrapper"]
    FSM --> HAL
    T --> HAL
    HAL --> GPIO["GPIO driver"]
    GPIO --> PD["PD12 LED"]
    FSM -->|"Transition frame"| CAN["CAN loopback (RAM)"]
    APP -->|"Drain RX queue"| CAN
```

The firmware has a cooperative execution model. The only configured interrupt
in this path is SysTick, which increments a counter; the main loop performs
application processing. No tasks, thread scheduler or operating system are
required on the MCU.

## 2. Startup and core support

### 2.1 Startup assembly

File: [startup/startup_stm32f407vgtx.s](../startup/startup_stm32f407vgtx.s)

The vector table contains the initial stack pointer and interrupt handler
addresses. On reset, the processor enters Reset_Handler, which initializes
the C runtime:

1. Establishes the stack pointer.
2. Copies initialized global/static data from its Flash load location into RAM.
3. Clears BSS (zero-initialized global/static storage).
4. Calls __libc_init_array() for runtime initialization.
5. Calls main(). If it returns, startup enters an infinite loop.

Many interrupt handlers have weak aliases for Default_Handler.
The actual SysTick_Handler() from the time driver overrides its weak alias.
The vector table still includes EXTI entries, but the firmware no longer
configures EXTI0 for the button.

### 2.2 Main entry point

File: [core/src/main.c](../core/src/main.c)

Initialization order:

```c
time_init();
gpio_init();
user_button_init();
printf("System ready!\n");
app_init();
app_run();
```

Hardware is initialized before the application. app_run() never returns in
normal operation.

### 2.3 Register definitions

File: [core/inc/stm32f4xx.h](../core/inc/stm32f4xx.h)

This local header defines peripheral base addresses and memory-mapped register
macros. For example, GPIOA_IDR represents an access to the GPIOA input data
register. The volatile access tells the compiler that hardware may change
the register independently of program execution.

The header still provides unused general-purpose registers; having a
definition is not the same as configuring or enabling a peripheral.

### 2.4 C library support and memory

| File | Responsibility |
| --- | --- |
| [core/src/syscalls.c](../core/src/syscalls.c) | Provides low-level library stubs and _write() support for printf. |
| [core/src/sysmem.c](../core/src/sysmem.c) | Implements _sbrk() for C-library heap growth. |
| [stm32f407vgtx_flash.ld](../stm32f407vgtx_flash.ld) | Describes memory regions and section placement, including vector table, initialized data, BSS, heap and stack. |

The current printf path writes to ITM stimulus port 0. It is not a UART
serial interface. The send routine includes a blocking wait for stimulus-port
readiness; logging behavior therefore depends on trace/debug configuration.
This is separate from the non-blocking button and LED logic.

## 3. Hardware drivers

### 3.1 Time driver

Files: [time.c](../drivers/time/src/time.c), [time.h](../drivers/time/inc/time.h)

Provides a shared millisecond counter:

```c
volatile uint32_t tick_count = 0;

void SysTick_Handler(void)
{
    tick_count++;
}
```

time_init() configures the SysTick reload value as 15,999, uses the CPU clock
and enables the counter and interrupt. At 16 MHz, 16,000 clock cycles give
a nominal 1 ms tick.

| Function | Responsibility |
| --- | --- |
| time_init() | Configure SysTick. |
| get_tick_count() | Read the current 32-bit counter. |
| delay_ms(ms) | Busy-wait for an elapsed interval; not used by the normal application loop. |
| SysTick_Handler() | Increment the counter on each timer interrupt. |

The code uses unsigned difference calculations such as
`now - last_tick` to handle 32-bit counter wraparound for short elapsed
intervals. If the CPU clock is changed, the SysTick reload must be revisited.

### 3.2 GPIO driver

Files: [gpio.c](../drivers/gpio/src/gpio.c), [gpio.h](../drivers/gpio/inc/gpio.h)

Controls the green LED, PD12. gpio_init() enables GPIOD's AHB1 clock (bit 3)
and configures MODER bits 25:24 to 01 (output mode).

| Function | Responsibility |
| --- | --- |
| gpio_init() | Enable and configure GPIOD / PD12. |
| gpio_write(state) | Set or clear GPIOD ODR bit 12; 0 = off, nonzero = on. |
| gpio_toggle() | Invert GPIOD ODR bit 12. |

This module owns the physical LED output access, but not the decision about
when to light or toggle the LED.

### 3.3 USER button hardware initialization

Files: [user_button.c](../drivers/user_button/src/user_button.c),
[user_button.h](../drivers/user_button/inc/user_button.h)

user_button_init() enables GPIOA's AHB1 clock (bit 0) and clears the PA0
MODER field (bits 1:0) to configure an input. It does not enable SYSCFG,
EXTI0 or the corresponding NVIC interrupt.

The driver initializes hardware only. Actual sampling and debounce are owned
by the application button module.

| Register | Bit/field | Intended configuration |
| --- | --- | --- |
| RCC_AHB1ENR | 0 | GPIOA clock enabled |
| RCC_AHB1ENR | 3 | GPIOD clock enabled |
| GPIOA_MODER | 1:0 | Input (00) |
| GPIOD_MODER | 25:24 | Output (01) |
| SYSTICK_LOAD | reload | 15999 |
| SYSTICK_CTRL | bits 2:0 | 111 after initialization |
| EXTI_IMR / RTSR / FTSR | bit 0 | Not enabled by the application after reset |
| NVIC_ISER0 | bit 6 | EXTI0 IRQ not enabled by the application after reset |

The current button driver does not explicitly configure PA0's internal pulls.
It relies on the board's button circuit and default pull configuration.

## 4. Application modules

### 4.1 Application coordinator

Files: [app.c](../app/src/app.c), [app.h](../app/inc/app.h)

app_init() initializes the software CAN backend, initializes the button,
registers the FSM event handler as its callback, initializes the FSM and
records the starting time for button sampling.

app_run() continuously calls app_tick(). Each iteration:

```c
uint32_t now = get_tick_count();

if ((now - last_button_tick) >= BUTTON_PERIOD_MS)
{
    last_button_tick = now;
    button_tick();
}

sm_tick();
```

It then drains the CAN receive queue using can->receive(&f). The current
receive loop does not perform further application-level actions on frames.

BUTTON_PERIOD_MS = 1U schedules a sample on a newly observed millisecond,
rather than at every CPU loop iteration. sm_tick() and CAN polling are not
rate-limited by this condition. If the application falls behind, the button
sample is delayed, not replayed multiple times.

### 4.2 Button and debounce

Files: [button.c](../app/src/button.c), [button.h](../app/inc/button.h)

The button module reads the actual GPIOA input on each scheduled sampling call,
filters mechanical bounce and emits an event only when its accepted stable
state changes.

Internal fields:

| Field | Role |
| --- | --- |
| raw_level | Most recently sampled physical PA0 level, 0 or 1. |
| stable_state | Last accepted debounced level, 0 or 1. |
| debounce | Number of consecutive samples differing from the accepted state. |
| event_cb | Registered function pointer used to deliver accepted events. |

The internal instance is private to the C module; there is no ISR event flag.

Each button_tick() performs a new hardware read:

```c
btn.raw_level = (GPIOA_IDR >> 0) & 1;
```

If the raw value differs from the accepted state, the counter increases. Once
DEBOUNCE_TICKS = 20U is reached, the accepted state is updated and the counter
reset. If a sample equals the accepted state before confirmation, the counter
returns to zero.

```mermaid
flowchart TD
    A["Read PA0"] --> B{"raw_level differs from stable_state?"}
    B -->|No| C["Reset debounce counter"]
    B -->|Yes| D["Increment debounce counter"]
    D --> E{"Counter reached 20?"}
    E -->|No| F["Wait for next sample"]
    E -->|Yes| G["Update stable_state; reset counter"]
    G --> H["Call registered callback if present"]
    H --> I["0 to 1: PRESS / 1 to 0: RELEASE"]
```

Example: button initially released, with an unstable contact during sampling.

| Sample | Raw PA0 | Counter after processing | Stable state | Event |
| --- | ---: | ---: | ---: | --- |
| 1 | 1 | 1 | 0 | None |
| 2 | 0 | 0 | 0 | None |
| 3 | 1 | 1 | 0 | None |
| 4–21 | 1 | 2–19 | 0 | None |
| 22 | 1 | 0 (threshold reached) | 1 | PRESS |
| 23 (still held) | 1 | 0 | 1 | None |

At the nominal 1 ms interval, validation takes approximately 20 ms.
The actual time depends on sample scheduling. This filters short changes
observed by the sampler; it does not prove that the signal was constant between
samples.

| Public function | Role |
| --- | --- |
| button_init() | Reset raw/stable state and debounce counter. |
| button_set_callback(cb) | Register the event consumer. |
| button_tick() | Sample, debounce and dispatch accepted transitions. |
| button_is_pressed() | Return the accepted logical button state. |

app_init() registers sm_handle_event as the callback. PRESS and RELEASE
are both emitted, but only PRESS is mapped to FSM state transitions.

### 4.3 State machine (FSM)

Files: [state_machine.c](../app/src/state_machine.c),
[state_machine.h](../app/inc/state_machine.h)

The table-driven FSM owns the current state and selects behavior based on
accepted button events. An enum identifies the four states.

```mermaid
stateDiagram-v2
    [*] --> OFF
    OFF --> ON: EVENT_BTN_PRESS
    ON --> BLINK_SLOW: EVENT_BTN_PRESS
    BLINK_SLOW --> BLINK_FAST: EVENT_BTN_PRESS
    BLINK_FAST --> OFF: EVENT_BTN_PRESS
```

| State / enum value | Per-state behavior |
| --- | --- |
| STATE_OFF / 0 | Write LED off |
| STATE_ON / 1 | Write LED on |
| STATE_BLINK_SLOW / 2 | Toggle every 1000 ms |
| STATE_BLINK_FAST / 3 | Toggle every 200 ms |

Each transition descriptor contains a source state, event, guard-function
pointer and destination state. next_state() scans the transition table
and chooses the first matching rule whose guard returns true. If none matches,
the current state remains unchanged.

sm_handle_event() follows this order when a state changes:

1. Determine the next state via next_state().
2. Construct and attempt to enqueue the CAN transition frame.
3. Invoke the old state's exit action.
4. Update current_state.
5. Invoke the new state's entry action.

The three action tables are:

| Table | Use |
| --- | --- |
| entry_actions[] | Reset the iteration counter and LED timestamp; configure blink period where applicable. |
| exit_actions[] | All entries currently point to an empty exit action. |
| actions[] | Execute the current state behavior whenever sm_tick() runs. |

A blink transition resets the toggle timestamp but does not force the LED to
a specific output level. The first toggle occurs after the configured interval.
The led_state variable is assigned by the OFF/ON entry actions, but the actual
output is controlled through the state actions and GPIO driver.

| Public function | Responsibility |
| --- | --- |
| sm_init() | Set the initial state to OFF and initialize timing. |
| sm_handle_event(event) | Evaluate and apply a transition. |
| sm_tick() | Increment the internal counter and run the selected state action. |
| sm_get_state() | Return the current state. |
| sm_get_timer() | Return the internal state iteration counter. |

**Important:** state_timer counts calls to sm_tick(), not milliseconds,
because sm_tick() executes every main-loop iteration. LED timing is based
on the separate SysTick time source.

### 4.4 Guards

Files: [guards.c](../app/src/guards.c), [guards.h](../app/inc/guards.h)

A guard is an additional condition that must pass before a matching transition
is allowed. The current tguard() always returns true. It does not perform
debounce; that responsibility belongs to the button module.

A future change could introduce conditions such as readiness or fault checks
without redesigning the transition table.

### 4.5 LED timing logic

Files: [led.c](../app/src/led.c), [led.h](../app/inc/led.h)

The LED module manages elapsed time using the Led structure:

| Member | Role |
| --- | --- |
| last_tick | Timestamp of the most recent toggle/initialization. |
| period_ms | Time interval between toggles. |

```c
uint32_t now = hal_get_tick();

if ((now - led->last_tick) >= led->period_ms)
{
    led->last_tick = now;
    led_toggle();
}
```

There is no blocking delay. Other application logic continues between toggles.
If the loop is delayed, the implementation performs one toggle when next
serviced; it does not replay missed toggles.

| State | Toggle interval | Complete on/off cycle (nominal) |
| --- | ---: | ---: |
| Slow blink | 1000 ms | 2000 ms |
| Fast blink | 200 ms | 400 ms |

led_init() initializes the timing fields; led_tick() checks the interval;
led_toggle() invokes the HAL wrapper. Timing state is instance-based,
although the physical output currently always targets PD12.

### 4.6 HAL wrapper

Files: [hal_wrapper.c](../app/src/hal_wrapper.c),
[hal_wrapper.h](../app/inc/hal_wrapper.h)

A small custom abstraction; **not the STM32Cube HAL library**.

| Wrapper function | Underlying driver function |
| --- | --- |
| hal_get_tick() | get_tick_count() |
| hal_write_led(state) | gpio_write(state) |
| hal_toggle_led() | gpio_toggle() |

The FSM and LED module use this interface instead of writing GPIO registers
themselves. The button currently reads its GPIO register directly; the
wrapper does not abstract all hardware in the firmware.

### 4.7 CAN interface and software loopback

Files: [can_if.h](../app/inc/can_if.h),
[can_loopback.h](../app/inc/can_loopback.h),
[can_loopback.c](../app/src/can_loopback.c)

The generic can_driver_t interface groups function pointers for:

- init(): reset the driver.
- send(frame): enqueue/send a frame, returning a success flag.
- receive(out): fetch the next frame, returning false if unavailable.

The frame holds an identifier, a data length and up to eight payload bytes.
The current backend, CAN_LOOPBACK, stores frames in a circular RAM buffer
with 16 slots and a usable capacity of 15 (one slot distinguishes full from
empty). Head is the next write position and tail is the next read position.
When full, send returns false. The FSM currently ignores this return value.

For each state change the FSM sends:

```c
can_frame_t f = {
    .id = 0x100,
    .dlc = 2,
    .data = { current_state, new_state }
};
```

For example, OFF to ON produces ID 0x100, DLC 2, data 00 01.
The application polls the same loopback receive queue and drains it.

This is a software simulation of message transport, not a configured CAN
peripheral, a transceiver or a physical CAN-bus loopback. Frames are not sent
outside the MCU by the current implementation.

## 5. Example execution: one successful press

```mermaid
sequenceDiagram
    participant H as PA0
    participant A as app_tick
    participant B as button_tick
    participant F as FSM
    participant C as CAN loopback
    participant G as PD12 via HAL/GPIO
    loop Scheduled sampling
        A->>B: button_tick()
        B->>H: Read input level
        H-->>B: 1
        Note over B: Repeat until 20 qualifying samples
    end
    B->>F: EVENT_BTN_PRESS
    F->>F: Select OFF to ON
    F->>C: Frame 0x100, data 00 01
    F->>F: Exit old state, set ON, enter ON
    A->>F: sm_tick()
    F->>G: Set LED on
    A->>C: Drain receive queue
```

Holding the button does not create another accepted transition. Releasing it
for enough consecutive samples emits RELEASE and returns the button's stable
state to 0, allowing a future press to generate another event.

## 6. Debugging and future verification

These are useful observation points in a Debug build, not an implemented
automated test suite.

| Component | GDB breakpoint / expression | Expected observation |
| --- | --- | --- |
| Time | tick_count | Advances when SysTick runs. |
| Scheduler | last_button_tick, now in app_tick | Samples after a new millisecond is observed. |
| Button | btn.raw_level, btn.stable_state, btn.debounce | Accepted edge after 20 qualifying samples. |
| FSM | current_state, breakpoint in sm_handle_event | One state change per accepted press, none on release. |
| LED | fsm_led.period_ms, fsm_led.last_tick | 1000/200 ms configured in blink states. |
| CAN | Breakpoints in loop_send and loop_receive | Transition frame enqueued and drained. |

Private/static variables are debug inspection points, not public API contracts.
Locals are visible only in their scope, and compiler optimization may remove
or alter debugger visibility.

For automated on-target testing later, pytest can coordinate flashing, reset,
GDB and OpenOCD on Ubuntu. However, debugger halts distort live timing;
validating debounce time, repeated physical button input and LED toggle
accuracy requires a free-running measurement method. External GPIO stimulus
and measurement could be added in a future HIL setup.

For build and programming commands, see [Build System](build-system.md).
