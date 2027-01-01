# Testing strategy and test cases

[Back to README](../README.md)

The purpose of testing is to verify the application logic on a PC before executing it on the STM32. The main technique is **state transition testing**: start in a known state, supply an event, and verify the resulting state. Timing boundaries, button debouncing and CAN frame integrity complement the FSM transition tests.

The test cases below use the **Arrange–Act–Assert (AAA)** structure:

- **Arrange:** establish the initial state, configure test doubles and prepare input data.
- **Act:** call the function under test or execute the specified event sequence.
- **Assert:** verify the expected state, event, counter or frame.

## Test framework and levels

| Level | Framework / tools | What is exercised |
| --- | --- | --- |
| Unit/component | [Unity](../Tests/Unit/Unity/), C, CTest | FSM transitions and timing, button logic, LED timing, application coordination and CAN loopback. Parameterized functions execute several test vectors. |
| Software integration | [pytest](../Tests/Integration/tests/), Python `ctypes` | Real C application modules compiled as a shared library, with simulated hardware input and time. Tests verify the interaction between the button, FSM, LED and CAN modules. |

Both levels are **host-based**, rather than hardware-in-the-loop tests. [CMake](cmake.md) builds and registers the tests; see [running the tests](run-tests.md) for execution instructions.

The arrows below show function calls and simulated data flow, not physical hardware connections. Both test levels execute the real application modules; the fakes supply controlled inputs and replace hardware-dependent operations.

```mermaid
flowchart TD
    UNITY["Unity / C"] -->|Call C functions| APP["C application modules (TEST=1)"]
    PY["pytest"] --> CT["ctypes / stm32_sm shared library"]
    CT -->|Call C functions| APP
    UNITY -->|Configure and inject test data| FAKE["Hardware and guard fakes"]
    CT -->|Configure and inject test data| FAKE
    FAKE -->|Simulated button input| APP
    APP -->|Clock, LED and guard calls| FAKE
    APP <-->|Send / receive frames| CAN["CAN loopback"]
```

| [Test double](../Tests/Fakes/Src/) | Purpose |
| --- | --- |
| `fake_button_isr` | Supplies raw button levels and sets the event flag without physical GPIO or interrupts. |
| `fake_hal` | Simulates the millisecond clock and counts LED toggles. `hal_write_led()` is a no-op; the physical LED level is not verified. |
| `fake_tguard` | Controls the transition guard so a test can accept or reject a transition. |
| `fake_fsm` | Records the last event and event count when explicitly registered as a button callback in component tests. Integration tests use the real FSM callback instead. |

### Interpreting time and input

- Raw button input `1` means pressed (active high); `0` means released. A stable change is confirmed after three consecutive button ticks. These are calls to the application or button processing functions, **not a fixed three-millisecond delay**.
- A debounced press, with the transition guard true, changes the FSM state immediately. The 1000 ms and 200 ms intervals determine when the LED toggles in its blinking modes; they are not conditions for changing state.
- The millisecond clock returned by `hal_get_tick()` and the FSM iteration counter returned by `sm_get_timer()` are different values. The latter counts calls to `sm_tick()` and resets on entry to a new state.
- Reinitializing the application with `app_init()` sets the FSM to OFF and resets the internal button state; in a test build it also resets the simulated clock. This is a reset operation, not a button-triggered transition.

## State transition matrix

State names are shown without the `STATE_` prefix for clarity.

```mermaid
stateDiagram-v2
    [*] --> OFF
    OFF --> ON : Valid press
    ON --> BLINK_SLOW : Valid press
    BLINK_SLOW --> BLINK_FAST : Valid press
    BLINK_FAST --> OFF : Valid press
```

| Starting state | Input / condition | Expected state | Tests |
| --- | --- | --- | --- |
| — | FSM initialization | OFF | Unity: state transitions (zero presses) |
| ON | Application reinitialization | OFF | Unity: application initialization |
| OFF | Press, guard true | ON | Unity: state transitions and guard; pytest: first press |
| ON | Press, guard true | BLINK_SLOW | Unity: state transitions; pytest: second press |
| BLINK_SLOW | Press, guard true | BLINK_FAST | Unity: state transitions; pytest: third press |
| BLINK_FAST | Press, guard true | OFF | Unity: state transitions; pytest: fourth press |
| Each of the four states | Release or timeout event | Unchanged | Unity: no-transition scenarios (8 combinations) |
| OFF | Press, guard false | OFF | Unity: guard scenarios |

Guard rejection is tested from OFF. The same guard is used by the other three transitions, but guard rejection from those states is not separately tested. Unity FSM tests inject events directly into the FSM. The pytest press scenarios go through button debouncing and release the button between successive presses.

## Unity component tests (18 functions)

The tables use the **CTest names** generated by [extract_tests.py](../Tests/Unit/extract_tests.py); the C test functions have the suffix `_parameterized`. Each executable runs one registered Unity function, which may contain multiple test vectors.

### FSM — [test_state_machine.c](../Tests/Unit/Src/test_state_machine.c)

| CTest name | Arrange — initial conditions | Act — operation | Assert — expected result |
| --- | --- | --- | --- |
| `test_state_transitions` | Call `sm_init()` for each case; the FSM starts in OFF and the guard permits transitions. | Call `sm_handle_event(EVENT_BTN_PRESS)` zero, one, two, three or four times. | Read `sm_get_state()`: after 0 presses OFF, after 1 ON, after 2 BLINK_SLOW, after 3 BLINK_FAST, after 4 OFF. |
| `test_blink_toggles_led_after_interval` | Reset the simulated clock and FSM, then send two press events to enter BLINK_SLOW or three to enter BLINK_FAST. | Set the simulated clock to 999 and then 1000 ms for slow mode, or 199 and then 200 ms for fast mode. Call `sm_tick()` at each timestamp. | The fake LED toggle count is zero immediately before the interval and exactly one when the interval is reached. |
| `test_blink_timeout_behavior` | Reset the FSM and fake HAL. Enter BLINK_SLOW or BLINK_FAST using direct press events. | For each test timestamp, call `sm_tick()` at every completed interval and at the final timestamp. Slow: 0, 999, 1000, 1500, 2000 ms. Fast: 0, 199, 200, 350, 400 ms. | Toggle counts for either set of timestamps are respectively 0, 0, 1, 1, 2. A partial interval does not produce an extra toggle. |
| `test_timer_resets_on_state_change` | Initialize the FSM and enter the predecessor state (OFF, ON, BLINK_SLOW or BLINK_FAST). Call `sm_tick()` so its iteration counter is greater than zero. | Send one valid press to trigger the next transition. Then set the fake time to 100 ms and call `sm_tick()` once. | The FSM enters the expected destination, its iteration counter is zero immediately after the transition, and it becomes one after the next tick. |
| `test_next_state_returns_current_when_no_transition` | Initialize the FSM and use press events to enter each of the four possible states. Verify the starting state. | Separately send `EVENT_TIMEOUT` and `EVENT_BTN_RELEASE` to each state (eight cases). | `sm_get_state()` remains equal to the starting state for every case. |
| `test_guard_always_true` | Initialize in OFF and configure the fake guard to false or true. | Call `sm_handle_event(EVENT_BTN_PRESS)` once per case. | With the guard false, the FSM remains OFF. With the guard true, the FSM enters ON. |

These FSM tests exercise transitions by calling the event handler directly; they do not simulate the physical button or test debouncing.

### Button — [test_button.c](../Tests/Unit/Src/test_button.c)

For each sequence, inject every raw level through `fake_button_isr()` and call `button_tick()` once after that sample. The fake FSM callback records the last event; `button_is_pressed()` reports the debounced level.

| CTest name | Arrange — initial conditions | Act — operation | Assert — expected result |
| --- | --- | --- | --- |
| `test_button_press_scenarios` | Reset the button to released, clear the fake event recorder and register the fake callback. | Apply three separate input sequences: stable press `1,1,1`; bouncing press `1,0,1,1,1`; incomplete press `1,1`. | Stable and bouncing cases: last event is PRESS and the button is pressed. Incomplete case: last event is NONE and the button remains released. |
| `test_button_release_scenarios` | Reset the button to released and clear the fake event recorder before each case. | First apply `1,1,1` to confirm a press. Then apply stable release `0,0,0`, bouncing release `0,1,0,0,0` or incomplete release `0,0`. | Stable and bouncing cases: last event is RELEASE and the button is released. Incomplete case: the last recorded event remains PRESS and the button remains pressed. |
| `test_button_is_pressed_scenarios` | Initialize a released button and reset the fake event recorder. | Apply idle input `0,0,0`, stable press `1,1,1`, or press followed by release `1,1,1,0,0,0` in independent cases. | `button_is_pressed()` returns false, true and false, respectively. |

### LED — [test_led.c](../Tests/Unit/Src/test_led.c)

| CTest name | Arrange — initial conditions | Act — operation | Assert — expected result |
| --- | --- | --- | --- |
| `test_led_init` | Reset the fake HAL and set its clock to 0, 1234 or 9999 ms in separate cases. Prepare an LED instance. | Call `led_init(&led, 500)`. | `led.last_tick` equals the initial simulated timestamp and the fake LED toggle count is zero. |
| `test_led_tick` | Reset the simulated clock and initialize an LED with a 500 ms interval. Use the same LED instance throughout the sequence. | Set the clock successively to 0, 100, 499, 500, 750, 1000 and 1500 ms, calling `led_tick()` after each change. | The cumulative toggle counts are respectively 0, 0, 0, 1, 1, 2, 3. No extra toggle occurs at an incomplete interval. |

### Application — [test_app.c](../Tests/Unit/Src/test_app.c)

These tests verify initialization and event delivery through `app_tick()`. The initialization test uses the real FSM callback. The other five tests call `app_init()` and then explicitly replace its real callback with `fake_fsm_push_event`. They reset the event recorder and check both the event type and count; the integration tests separately verify that the real FSM receives button events.

For a listed input sequence, the test injects each raw level and executes one application tick. The application test helper advances simulated time by 1 ms for each tick; the button debounce rule itself still counts calls, not elapsed milliseconds.

| CTest name | Arrange — initial conditions | Act — operation | Assert — expected result |
| --- | --- | --- | --- |
| `test_app_init` | Initialize with the real callback. Inject a valid press until the FSM is ON and the internal button state is pressed. Set the simulated clock to 250 ms. | Call `app_init()` again, without generating a new button event. | The clock is reset to 0 ms, `button_is_pressed()` returns false, and the FSM returns to OFF. |
| `test_app_tick_press` | Initialize the application with the button released, register the fake callback and clear the event recorder. | Apply three independent sequences through `app_tick()`: stable press `1,1,1`; bouncing press `1,0,1,1,1`; press and hold `1,1,1,1,1`. | For each case, the last event is PRESS and the total recorded event count is exactly one, including when the button remains held. |
| `test_app_tick_release` | Initialize with the fake callback, then confirm a press with `1,1,1`. Verify that the button is pressed and exactly one PRESS was recorded. Clear the event recorder. | Apply release sequences `0,0,0`, `0,1,0,0,0` or `0,0,0,0,0` through application ticks in separate cases. | The button becomes released, the last event is RELEASE, and exactly one release event is recorded per case. |
| `test_app_tick_no_event` | Initialize the application with an idle, released button; register the fake callback and clear the event recorder. | Run five application ticks without injecting new input. In a separate case, inject low input `0` before each of five application ticks. | Last event remains NONE and the recorded event count remains zero in both cases. Unchanged idle input does not emit a release event. |
| `test_app_tick_bounce` | Initialize with the button released, register the fake callback and clear the event recorder. | Inject `1,0,1`, `0,1,0` or `1,1,0,1,1,0` through application ticks in independent cases. None contains three consecutive high samples. | The button remains released, the last event is NONE, and the recorded event count is zero. |
| `test_app_tick_stable_no_new_event` | Initialize with the fake callback, confirm a valid press, verify exactly one PRESS event and clear the event recorder while leaving the button pressed. | Run five application ticks without new input. In a separate case, inject high input `1` before each of five application ticks. No release is injected in either case. | The button remains pressed, the last event remains NONE, and no new events are recorded. No additional PRESS event is observed during the five held ticks. |

### CAN loopback — [test_can_loopback.c](../Tests/Unit/Src/test_can_loopback.c)

| CTest name | Arrange — initial conditions | Act — operation | Assert — expected result |
| --- | --- | --- | --- |
| `test_can_loopback` | Initialize the RAM-based CAN loopback and prepare four frame vectors with IDs `0x100`, `0x200`, `0x321`, `0x555`, different DLCs and payloads. | For each vector, call `CAN_LOOPBACK.send()` and then `CAN_LOOPBACK.receive()` before sending the next frame. | Initialization, send and receive succeed; each received frame has the same ID, DLC and payload bytes as the transmitted frame. |

The current CAN component test verifies frame integrity. Complementary tests covering FIFO ordering, buffer-full and buffer-empty conditions, and circular buffer wrap-around are planned as part of the future on-target firmware testing framework.

## pytest integration tests (8 functions)

The tests load `stm32_sm` through the fixtures in [conftest.py](../Tests/Integration/tests/conftest.py). They use the actual application and FSM modules, but simulated input and time.

A debounced press here means injecting `1` once with `fake_button_isr()`, then calling `app_tick()` three times. For a release, the test injects `0` and calls `app_tick()` three times. Unless otherwise specified, each test starts by calling `app_init()`.

### Button-to-FSM transitions

| Test function | Arrange — initial conditions | Act — operation | Assert — expected result |
| --- | --- | --- | --- |
| [`test_press_triggers_fsm`](../Tests/Integration/tests/test_integration_fsm.py) | Initialize the application with the real callback; FSM starts in OFF. | Inject the first debounced press. | `sm_get_state()` returns ON. |
| [`test_second_press_transitions_to_blink_slow`](../Tests/Integration/tests/test_second_press_transitions_to_blink_slow.py) | Initialize, inject a valid press and verify ON, then inject a debounced release. | Inject the second debounced press. The simulated clock is not advanced to wait for a timeout. | `sm_get_state()` returns BLINK_SLOW. The release between presses allows a new press event. |
| [`test_third_press_transitions_to_blink_fast`](../Tests/Integration/tests/test_third_press_transitions_to_blink_fast.py) | Initialize, perform two debounced presses with a release between them, verify ON and BLINK_SLOW in order, then release the button. | Inject the third debounced press. | `sm_get_state()` returns BLINK_FAST. |
| [`test_fourth_press_returns_to_off`](../Tests/Integration/tests/test_fourth_press_returns_to_off.py) | Initialize and perform three debounced presses, releasing the button between presses. Verify ON, BLINK_SLOW and BLINK_FAST in order, then release the button. | Inject the fourth debounced press. | `sm_get_state()` returns OFF, completing the four-state cycle. |

### LED timing, FSM counter and CAN reporting

| Test function | Arrange — initial conditions | Act — operation | Assert — expected result |
| --- | --- | --- | --- |
| [`test_blink_slow_toggles_every_second`](../Tests/Integration/tests/test_blink_slow_toggles_every_second.py) | Initialize, enter ON with a debounced press, release the button, set simulated time to 0 ms and enter BLINK_SLOW with a second press. Verify the state and reset the LED toggle count. | Set the fake clock to 1000 ms, call `app_tick()`, then set it to 2000 ms and call `app_tick()` again. | LED toggle count is exactly one at 1000 ms and exactly two at 2000 ms. |
| [`test_blink_fast_toggles_every_200ms`](../Tests/Integration/tests/test_blink_fast_toggles_every_200ms.py) | Initialize and perform three debounced presses with releases between them. Verify ON, BLINK_SLOW and BLINK_FAST. | Set the fake clock to 0, 200 and 400 ms, calling `app_tick()` once at each timestamp. | LED toggle count is respectively zero, one and two. |
| [`test_state_timer_increments`](../Tests/Integration/tests/test_state_timer_increments.py) | Call `app_init()` and verify that `sm_get_timer()` is zero. No button event or new simulated time is injected. | Call `app_tick()` three times. | `sm_get_timer()` is exactly three. It counts FSM iterations, not elapsed milliseconds. |
| [`test_can_fsm_transition`](../Tests/Integration/tests/test_can_fsm_transition.py) | Initialize the application with the real FSM callback and the RAM-based CAN loopback. FSM starts in OFF. | Inject raw level `1` and call `button_tick()` three times, which delivers PRESS to the real FSM. Call `sm_tick()`, then read the queued frame directly through the CAN fixture before `app_tick()` can drain it. | CAN receive succeeds. The frame reports OFF → ON: ID `0x100`, DLC 2, data byte 0 = 0 (OFF), data byte 1 = 1 (ON). |

## Verification boundaries

- The suite covers all four valid FSM transitions and selected non-transition cases; it does not claim exhaustive state/event or branch coverage.
- Simulated time and button input do not test physical LED levels, GPIO/EXTI/SysTick registers, interrupt latency or real-time debounce.
- CAN tests exercise a RAM-based backend, not a physical CAN bus. Complementary buffer behavior will be exercised in the planned on-target firmware tests.
- Coverage reports identify exercised and unexercised code but cannot replace on-target testing. Hardware-dependent verification is planned for a future version.

To see current pass/fail results, run the suites against freshly built binaries using [running the tests](run-tests.md).
