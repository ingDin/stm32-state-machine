#ifndef TIME_H
#define TIME_H

#include <stdint.h>

void time_init(void);          // Initialize SysTick and tick counter
uint32_t get_tick_count(void); // Return current tick count in milliseconds

#endif
