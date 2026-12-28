
#include <stdio.h>
#include "stm32f4xx.h"
#include "user_button.h"

void user_button_init(void)
{
    printf("INFO: User button init (B1: PA0 / Polling)\n");

    /* Enable clock for GPIOA */
    RCC_AHB1ENR |= (1U << 0);

    /* Configure PA0 as input */
    GPIOA_MODER &= ~(3U << (0 * 2));
}
