/* test_sensor.c - 投幣計數與 100 ms 防重複計數、紅外線遮斷器 */
#include <xc.h>
#include "unity.h"
#include "clock.h"
#include "sensor.h"

#define LOCKOUT_MS 100
#define BEAM_MS    20

/* RB0 出現一次下降緣：跟硬體一樣，旗標一定會立起來，INT0 有開才會進中斷 */
static void falling_edge(void)
{
    INTCONbits.INT0IF = 1;
    if (INTCONbits.INT0IE) sensor_int0_isr();
}

/* 光束維持 ms 毫秒，每 1 ms 讀一次；回傳最後讀到的結果 */
static unsigned char beam_for(unsigned char blocked, unsigned int ms)
{
    unsigned char result = 0;
    PORTBbits.RB1 = !blocked;               /* 擋住時是低電位 */
    while (ms--) {
        result = sensor_beam_blocked();
        advance_ms(1);
    }
    return result;
}

/* 等上一個測試的鎖定結束，並拿走剩下的硬幣 */
void setUp(void)
{
    (void)sensor_coin_take();
    advance_ms(LOCKOUT_MS);
    (void)sensor_coin_take();
    sensor_init();
    (void)beam_for(0, BEAM_MS + 1);
}

void tearDown(void) {}

static void init_enables_int0_on_falling_edge(void)
{
    INTCON2bits.INTEDG0 = 1;
    sensor_init();
    TEST_ASSERT_EQUAL(1, TRISBbits.TRISB0);
    TEST_ASSERT_EQUAL(0, INTCON2bits.INTEDG0);
    TEST_ASSERT_EQUAL(1, INTCONbits.INT0IE);
}

static void coin_is_counted_once_then_cleared(void)
{
    TEST_ASSERT_EQUAL(0, sensor_coin_take());
    falling_edge();
    TEST_ASSERT_EQUAL(1, sensor_coin_take());
    TEST_ASSERT_EQUAL(0, sensor_coin_take());
}

static void chatter_within_lockout_is_ignored(void)
{
    int i;
    unsigned int total = 0;
    for (i = 0; i < LOCKOUT_MS; i++) {      /* 抖動 99 ms */
        falling_edge();
        total += sensor_coin_take();
        if (i < LOCKOUT_MS - 1) advance_ms(1);
    }
    advance_ms(1);
    total += sensor_coin_take();            /* 這時重新打開 INT0，不能補算抖動 */
    TEST_ASSERT_EQUAL(1, INTCONbits.INT0IE);
    TEST_ASSERT_EQUAL(0, INTCONbits.INT0IF);
    total += sensor_coin_take();
    TEST_ASSERT_EQUAL(1, total);
}

static void next_coin_counts_after_lockout(void)
{
    falling_edge();
    TEST_ASSERT_EQUAL(1, sensor_coin_take());
    advance_ms(LOCKOUT_MS);
    (void)sensor_coin_take();
    falling_edge();
    TEST_ASSERT_EQUAL(1, sensor_coin_take());
}

/* 已知限制：出貨中主迴圈不呼叫 sensor_coin_take()，INT0 不會重新打開，第二枚會漏掉 */
static void second_coin_is_lost_while_not_polled(void)
{
    falling_edge();
    advance_ms(500);
    falling_edge();
    TEST_ASSERT_EQUAL(1, sensor_coin_take());
}

static void init_makes_the_beam_pin_an_input(void)
{
    TRISBbits.TRISB1 = 0;
    sensor_init();
    TEST_ASSERT_EQUAL(1, TRISBbits.TRISB1);
}

static void beam_changes_after_20_ms(void)
{
    TEST_ASSERT_EQUAL(0, beam_for(1, BEAM_MS));
    TEST_ASSERT_EQUAL(1, beam_for(1, 1));
    TEST_ASSERT_EQUAL(1, beam_for(0, BEAM_MS));
    TEST_ASSERT_EQUAL(0, beam_for(0, 1));
}

static void short_beam_changes_are_ignored(void)
{
    (void)beam_for(1, BEAM_MS - 1);
    TEST_ASSERT_EQUAL(0, beam_for(0, 1));
    TEST_ASSERT_EQUAL(0, beam_for(1, BEAM_MS));     /* 重新計時，不能接著算 */
    TEST_ASSERT_EQUAL(1, beam_for(1, 1));
    (void)beam_for(0, BEAM_MS - 1);
    TEST_ASSERT_EQUAL(1, beam_for(1, 1));
}

static void beam_does_not_count_as_a_coin(void)
{
    (void)beam_for(1, BEAM_MS + 1);
    TEST_ASSERT_EQUAL(0, sensor_coin_take());
    falling_edge();
    (void)beam_for(0, BEAM_MS + 1);
    TEST_ASSERT_EQUAL(1, sensor_coin_take());
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(init_enables_int0_on_falling_edge);
    RUN_TEST(coin_is_counted_once_then_cleared);
    RUN_TEST(chatter_within_lockout_is_ignored);
    RUN_TEST(next_coin_counts_after_lockout);
    RUN_TEST(second_coin_is_lost_while_not_polled);
    RUN_TEST(init_makes_the_beam_pin_an_input);
    RUN_TEST(beam_changes_after_20_ms);
    RUN_TEST(short_beam_changes_are_ignored);
    RUN_TEST(beam_does_not_count_as_a_coin);
    return UNITY_END();
}
