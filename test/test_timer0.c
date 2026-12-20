/* test_timer0.c - millis() 計時 */
#include <xc.h>
#include "unity.h"
#include "clock.h"

void setUp(void) {}
void tearDown(void) {}

static void each_interrupt_adds_1_ms(void)
{
    unsigned long t0 = millis();
    advance_ms(1);
    TEST_ASSERT_EQUAL(1, millis() - t0);
    advance_ms(120000);                 /* 超過 16 位元也要正確 */
    TEST_ASSERT_EQUAL(120001, millis() - t0);
}

static void isr_reloads_for_250_counts_and_clears_flag(void)
{
    TMR0L = 3;                          /* 進中斷前已經又數了 3 下 */
    INTCONbits.TMR0IF = 1;
    timer0_isr();
    TEST_ASSERT_EQUAL(256 - 250 + 3, TMR0L);     /* 延遲的 3 下要算進去，時間才不會越來越慢 */
    TEST_ASSERT_EQUAL(0, INTCONbits.TMR0IF);
}

static void init_starts_timer_at_low_priority(void)
{
    INTCON2bits.TMR0IP = 1;
    timer0_init();
    TEST_ASSERT_EQUAL(0, INTCON2bits.TMR0IP);
    TEST_ASSERT_EQUAL(1, INTCONbits.TMR0IE);
    TEST_ASSERT_EQUAL(1, T0CONbits.TMR0ON);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(each_interrupt_adds_1_ms);
    RUN_TEST(isr_reloads_for_250_counts_and_clears_flag);
    RUN_TEST(init_starts_timer_at_low_priority);
    return UNITY_END();
}
