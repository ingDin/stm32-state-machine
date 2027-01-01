/**
 * @file test_app.c
 * @brief Unity tests for application initialization and button events.
 */

#include "unity.h"
#include "app.h"
#include "fake_hal.h"
#include "fake_fsm.h"
#include "fake_button_isr.h"
#include "button.h"
#include "test_app.h"

typedef struct
{
    const char *description;
    int levels[8];
    unsigned int length;
} input_case_t;

/* app_init installs the real FSM callback. Replace it explicitly for tests
 * that observe events at the application/button boundary. */
static void init_event_test(void)
{
    app_init();
    fake_fsm_reset();
    button_set_callback(fake_fsm_push_event);
}

static void tick_app(void)
{
    fake_hal_set_tick(hal_get_tick() + 1);
    app_tick();
}

static void run_sequence(const int *levels, unsigned int length)
{
    for (unsigned int i = 0; i < length; i++)
    {
        fake_button_isr(levels[i]);
        tick_app();
    }
}

static void establish_pressed_state(void)
{
    const int press[] = {1, 1, 1};
    run_sequence(press, sizeof(press) / sizeof(press[0]));

    /* Prove the callback is connected before checking for no later events. */
    TEST_ASSERT_TRUE(button_is_pressed());
    TEST_ASSERT_EQUAL(EVENT_BTN_PRESS, fake_fsm_last_event());
    TEST_ASSERT_EQUAL_UINT32(1, fake_fsm_event_count());
    fake_fsm_reset();
}

void test_app_tick_press_parameterized(void)
{
    const input_case_t cases[] = {
        {"Press at debounce threshold", {1, 1, 1}, 3},
        {"Bounce then stable press", {1, 0, 1, 1, 1}, 5},
        {"Press followed by a held level", {1, 1, 1, 1, 1}, 5},
    };

    for (unsigned int i = 0; i < sizeof(cases) / sizeof(cases[0]); i++)
    {
        init_event_test();
        run_sequence(cases[i].levels, cases[i].length);

        TEST_ASSERT_EQUAL_MESSAGE(EVENT_BTN_PRESS, fake_fsm_last_event(), cases[i].description);
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(1, fake_fsm_event_count(), cases[i].description);
    }
}

void test_app_tick_release_parameterized(void)
{
    const input_case_t cases[] = {
        {"Release at debounce threshold", {0, 0, 0}, 3},
        {"Bounce then stable release", {0, 1, 0, 0, 0}, 5},
        {"Release followed by a stable low level", {0, 0, 0, 0, 0}, 5},
    };

    for (unsigned int i = 0; i < sizeof(cases) / sizeof(cases[0]); i++)
    {
        init_event_test();
        establish_pressed_state();
        run_sequence(cases[i].levels, cases[i].length);

        TEST_ASSERT_FALSE(button_is_pressed());
        TEST_ASSERT_EQUAL_MESSAGE(EVENT_BTN_RELEASE, fake_fsm_last_event(), cases[i].description);
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(1, fake_fsm_event_count(), cases[i].description);
    }
}

void test_app_init_parameterized(void)
{
    /* Initialize with the real callback, then dirty each observed state. */
    const int press[] = {1, 1, 1};
    app_init();
    run_sequence(press, sizeof(press) / sizeof(press[0]));
    TEST_ASSERT_TRUE(button_is_pressed());
    TEST_ASSERT_EQUAL(STATE_ON, sm_get_state());
    fake_hal_set_tick(250);
    TEST_ASSERT_EQUAL_UINT32(250, hal_get_tick());

    app_init();

    TEST_ASSERT_EQUAL_UINT32(0, hal_get_tick());
    TEST_ASSERT_FALSE(button_is_pressed());
    TEST_ASSERT_EQUAL(STATE_OFF, sm_get_state());
}

void test_app_tick_no_event_parameterized(void)
{
    /* Stable idle level, with and without new raw input samples. */
    for (int inject = 0; inject <= 1; inject++)
    {
        init_event_test();

        for (int t = 0; t < 5; t++)
        {
            if (inject)
                fake_button_isr(0);
            tick_app();
        }

        TEST_ASSERT_EQUAL(EVENT_NONE, fake_fsm_last_event());
        TEST_ASSERT_EQUAL_UINT32(0, fake_fsm_event_count());
    }
}

void test_app_tick_bounce_parameterized(void)
{
    const input_case_t cases[] = {
        {"Alternating, starting high", {1, 0, 1}, 3},
        {"Alternating, starting low", {0, 1, 0}, 3},
        {"Two incomplete high pulses", {1, 1, 0, 1, 1, 0}, 6},
    };

    for (unsigned int i = 0; i < sizeof(cases) / sizeof(cases[0]); i++)
    {
        init_event_test();
        run_sequence(cases[i].levels, cases[i].length);

        TEST_ASSERT_FALSE(button_is_pressed());
        TEST_ASSERT_EQUAL_MESSAGE(EVENT_NONE, fake_fsm_last_event(), cases[i].description);
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(0, fake_fsm_event_count(), cases[i].description);
    }
}

void test_app_tick_stable_no_new_event_parameterized(void)
{
    /* A held button must not produce another event, either with repeated
     * high samples or without any new interrupt. */
    for (int inject = 0; inject <= 1; inject++)
    {
        init_event_test();
        establish_pressed_state();

        for (int t = 0; t < 5; t++)
        {
            if (inject)
                fake_button_isr(1);
            tick_app();
        }

        TEST_ASSERT_TRUE(button_is_pressed());
        TEST_ASSERT_EQUAL(EVENT_NONE, fake_fsm_last_event());
        TEST_ASSERT_EQUAL_UINT32(0, fake_fsm_event_count());
    }
}
