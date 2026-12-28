
/**
 * @file button.h
 * @brief Debounced user button interface with event callback delivery.
 *
 * The button module periodically samples the raw input level, applies
 * debounce filtering, tracks a stable pressed/released state, and
 * notifies external modules (typically the FSM) when transitions occur.
 *
 * Integrated behavior:
 *   - Periodic input sampling (polling)
 *   - Debounce filtering
 *   - Stable state tracking (pressed / released)
 *   - Event callback for press/release notifications
 *   - TEST mode support via exported button_state_t instance
 */

#ifndef BUTTON_H
#define BUTTON_H

#include <stdbool.h>
#include "state_machine.h"   /**< For event_t */

/**
 * @brief Internal button state structure.
 *
 * Tracks the raw input level, debounced stable state,
 * and debounce counter.
 */
typedef struct
{
    int raw_level;          /**< Last sampled raw GPIO level */
    int stable_state;       /**< Debounced stable state (0 or 1) */
    unsigned int debounce;  /**< Debounce counter */
} button_state_t;

#if defined(TEST)
/**
 * @brief Exposed button instance for TEST mode.
 *
 * Allows unit tests to inspect and manipulate internal button state.
 */
extern button_state_t btn;
#endif

/**
 * @brief Callback type for delivering button events.
 *
 * External modules (typically the FSM) register a callback to receive
 * EVENT_BTN_PRESS and EVENT_BTN_RELEASE notifications.
 */
typedef void (*button_event_cb_t)(event_t event);

/**
 * @brief Initialize the button module.
 *
 * Resets internal state and prepares the module for sampling
 * and event generation.
 */
void button_init(void);

/**
 * @brief Periodic button processing.
 *
 * Samples the input, performs debounce filtering, detects stable
 * transitions, and invokes the registered event callback.
 *
 * @note Must be called periodically at a nominal interval of 1 ms
 *       by the application layer.
 */
void button_tick(void);

/**
 * @brief Check whether the button is currently pressed.
 *
 * @return true if the debounced stable state is pressed,
 *         false otherwise.
 */
bool button_is_pressed(void);

/**
 * @brief Register the callback for button events.
 *
 * Without a callback, no events are propagated to external modules.
 *
 * @param cb Callback function receiving event_t values.
 */
void button_set_callback(button_event_cb_t cb);

#endif /* BUTTON_H */
