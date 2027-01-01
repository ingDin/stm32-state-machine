#include "unity.h"
#include <string.h>
#include <stdio.h>
#include "test_led.h"
#include "test_button.h"
#include "test_state_machine.h"
#include "test_app.h"
#include "test_can_loopback.h"

typedef void (*test_fn_t)(void);

typedef struct
{
    const char *match;
    test_fn_t fn;
} test_entry_t;

static const test_entry_t tests[] = {
    {"test_state_transitions", test_state_transitions_parameterized},
    {"test_blink_toggles_led_after_interval", test_blink_toggles_led_after_interval_parameterized},
    {"test_blink_timeout_behavior", test_blink_timeout_behavior_parameterized},
    {"test_timer_resets_on_state_change", test_timer_resets_on_state_change_parameterized},
    {"test_next_state_returns_current_when_no_transition", test_next_state_returns_current_when_no_transition_parameterized},
    {"test_guard_always_true", test_guard_always_true_parameterized},
    {"test_button_press_scenarios", test_button_press_scenarios_parameterized},
    {"test_button_release_scenarios", test_button_release_scenarios_parameterized},
    {"test_button_is_pressed_scenarios", test_button_is_pressed_scenarios_parameterized},
    {"test_led_init", test_led_init_parameterized},
    {"test_led_tick", test_led_tick_parameterized},
    {"test_app_tick_press", test_app_tick_press_parameterized},
    {"test_app_tick_release", test_app_tick_release_parameterized},
    {"test_app_init", test_app_init_parameterized},
    {"test_app_tick_no_event", test_app_tick_no_event_parameterized},
    {"test_app_tick_bounce", test_app_tick_bounce_parameterized},
    {"test_app_tick_stable_no_new_event", test_app_tick_stable_no_new_event_parameterized},
    {"test_can_loopback", test_can_loopback_parameterized},
};


int main(int argc, char **argv)
{
    UNITY_BEGIN();

    (void)argc;

    // Compare the executable basename (with the Windows .exe suffix removed).
    const char *exe = argv[0];
    const char *slash = strrchr(exe, '/');
    if (slash != NULL)
        exe = slash + 1;
    slash = strrchr(exe, '\\');
    if (slash != NULL)
        exe = slash + 1;

    size_t name_len = strlen(exe);
    if (name_len > 4 && strcmp(exe + name_len - 4, ".exe") == 0)
        name_len -= 4;

    // Run only the exact registered name.
    for (size_t i = 0; i < sizeof(tests) / sizeof(tests[0]); i++)
    {
        if (strlen(tests[i].match) == name_len &&
            strncmp(exe, tests[i].match, name_len) == 0)
        {
            RUN_TEST(tests[i].fn);
            return UNITY_END();
        }
    }

    printf("ERROR: Unknown test executable: %s\n", exe);
    UNITY_END();
    return 1;
}
