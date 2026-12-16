/* clock.h - 讓時間前進：直接呼叫 Timer0 中斷，所以測到的是真正的 millis() */
#ifndef CLOCK_H
#define CLOCK_H

#include "timer0.h"

static void advance_ms(unsigned long ms)
{
    while (ms--) timer0_isr();
}

#endif
