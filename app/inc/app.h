/**
 * @file app.h
 * @brief Application control layer: initialization and periodic updates.
 *
 * The application module coordinates the system’s high‑level behavior by
 * initializing application components and providing a cooperative tick function that
 * updates button logic and the finite state machine (FSM).
 *
 * Integrated modules:
 *   - Button handler (debounce + event generation)
 *   - FSM (LED behavior control)
 *   - LED driver (ON/OFF/blink actions)
 *   - RAM-based CAN loopback
 *   - Millisecond time driver for scheduling button samples
 */

#ifndef APP_H
#define APP_H

/**
 * @brief Initialize all application modules.
 *
 * Performs:
 *   - CAN driver initialization
 *   - Button initialization + FSM event callback registration
 *   - FSM initialization and entry action execution
 */
void app_init(void);

/**
 * @brief Single application loop iteration.
 *
 * Executes:
 *   - button_tick(): debouncing + event dispatch when a new millisecond is observed
 *   - sm_tick(): per‑state FSM actions
 *   - CAN RX polling via can->receive()
 */
void app_tick(void);

/**
 * @brief Main application loop.
 *
 * Repeatedly calls app_tick() to process button events and FSM actions.
 */
void app_run(void);

#endif /* APP_H */
