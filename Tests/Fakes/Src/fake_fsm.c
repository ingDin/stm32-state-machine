/**
 * @file fake_fsm.c
 * @brief Event sink for button and application component tests.
 *
 * This module provides a minimal fake implementation of the FSM event
 * interface. Tests can push events with fake_fsm_push_event() and inspect
 * the last received event via fake_fsm_last_event(). The event count is also recorded;
 * fake_fsm_reset() clears both the count and last event.
 *
 * Tests register the sink as the button callback so events can be checked
 * independently of the real FSM.
 */

#include "fake_fsm.h"

static event_t last_event = EVENT_NONE;
static uint32_t event_count = 0;

void fake_fsm_reset(void)
{
    last_event = EVENT_NONE;
    event_count = 0;
}

void fake_fsm_push_event(event_t event)
{
    last_event = event;
    event_count++;
}

event_t fake_fsm_last_event(void)
{
    return last_event;
}

uint32_t fake_fsm_event_count(void)
{
    return event_count;
}
