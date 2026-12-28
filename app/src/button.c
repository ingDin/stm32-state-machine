
/**
 * @file button.c
 * @brief Debounced button implementation with event callback delivery.
 *
 * This module periodically samples the raw input level, applies
 * debounce filtering, tracks a stable pressed/released state,
 * and generates events when transitions occur.
 *
 * Events are forwarded to the registered callback, typically the FSM.
 *
 * In production mode, raw input is sampled from GPIOA (PA0).
 * In TEST mode, raw_level is controlled by the unit tests.
 */

#include "button.h"

#if !defined(TEST)
#include "stm32f4xx.h"
#endif

#include <stddef.h>

/** Number of consecutive samples required to confirm a state change */
#define DEBOUNCE_TICKS 20U

#if defined(TEST)
button_state_t btn = {0}; /**< Exposed for unit testing */
#else
static button_state_t btn = {0}; /**< Hidden in production mode */
#endif

/**
 * @brief Callback invoked when a button event is detected.
 */
static button_event_cb_t event_cb = NULL;

void button_set_callback(button_event_cb_t cb)
{
    event_cb = cb;
}

void button_init(void)
{
    btn.raw_level = 0;
    btn.stable_state = 0;
    btn.debounce = 0;
}

void button_tick(void)
{
#if !defined(TEST)
    /* Sample PA0 input level at every tick */
    btn.raw_level = (GPIOA_IDR >> 0) & 1;
#endif

    /* Debounce logic */
    if (btn.raw_level != btn.stable_state)
    {
        if (btn.debounce < DEBOUNCE_TICKS)
            btn.debounce++;

        if (btn.debounce >= DEBOUNCE_TICKS)
        {
            int previous = btn.stable_state;

            btn.stable_state = btn.raw_level;
            btn.debounce = 0;

            /* Generate events */
            if (event_cb)
            {
                if (previous == 0 && btn.stable_state == 1)
                    event_cb(EVENT_BTN_PRESS);

                if (previous == 1 && btn.stable_state == 0)
                    event_cb(EVENT_BTN_RELEASE);
            }
        }
    }
    else
    {
        btn.debounce = 0;
    }
}

bool button_is_pressed(void)
{
    return btn.stable_state == 1;
}
