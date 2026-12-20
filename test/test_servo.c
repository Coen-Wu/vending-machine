/*
 * test_servo.c - 8 路伺服 PWM 波形與雙擋門出貨動作
 *
 * 時間用 servo.h 的常數。CLOSED／OPEN 的脈寬只跟待機時的位置比較「有沒有動」，
 * 不寫死數字，所以實測後調整參數不會讓測試失敗。
 * 馬達 0~3 = 前擋門（待機時 CLOSED），4~7 = 後擋門（待機時 OPEN）。
 */
#include <string.h>
#include <xc.h>
#include "unity.h"
#include "clock.h"
#include "servo.h"

#define MOTORS      8
#define FRONT(slot) (1u << (slot))
#define REAR(slot)  (1u << ((slot) + 4))

static unsigned int  width_us[MOTORS];  /* 上一個週期量到的脈寬 */
static unsigned int  rest_us[MOTORS];   /* 待機時的脈寬 */
static unsigned long frame_us;          /* 上一個週期的總長度 */

/* 目前拉高的馬達腳，bit 0~3 = RC0~RC3，bit 4~7 = RA0~RA3 */
static unsigned char high_pins(void)
{
    return (unsigned char)((LATC & 0x0F) | (LATA & 0x0F) << 4);
}

/* Timer1 還要多久溢位（每 tick 0.5 us） */
static unsigned int tmr1_us(void)
{
    unsigned int loaded = ((unsigned int)TMR1H << 8) | TMR1L;
    return (65536u - loaded) / 2u;
}

/* 跑滿 20 ms 的 Timer1 中斷，量每支腳拉高多久 */
static void measure_frame(void)
{
    unsigned char m;
    frame_us = 0;
    memset(width_us, 0, sizeof width_us);
    while (frame_us < 20000) {
        servo_isr();
        frame_us += tmr1_us();
        for (m = 0; m < MOTORS; m++) {
            if (high_pins() & (1u << m)) width_us[m] += tmr1_us();
        }
    }
}

/* 不在待機位置的馬達，每顆一個 bit */
static unsigned char moved(void)
{
    unsigned char m, mask = 0;
    measure_frame();
    for (m = 0; m < MOTORS; m++) {
        if (width_us[m] != rest_us[m]) mask |= 1u << m;
    }
    return mask;
}

/* 時間前進 ms 並推進出貨動作 */
static void run_ms(unsigned long ms)
{
    while (ms--) {
        advance_ms(1);
        servo_update();
    }
}

/* 重新開機，等 8 顆馬達都啟動，記下待機位置 */
void setUp(void)
{
    servo_init();
    run_ms(MOTORS * SERVO_START_MS);
    measure_frame();
    memcpy(rest_us, width_us, sizeof rest_us);
}

void tearDown(void) {}

/* 目前有收到訊號的馬達數 */
static unsigned char running_motors(void)
{
    unsigned char m, n = 0;
    measure_frame();
    for (m = 0; m < MOTORS; m++) {
        if (width_us[m] != 0) n++;
        TEST_ASSERT_LESS_OR_EQUAL(SERVO_MAX_US, width_us[m]);   /* 一個週期只有一個脈衝 */
    }
    return n;
}

static void motors_start_one_at_a_time(void)
{
    unsigned char n;
    unsigned int waited = 0;
    servo_init();
    TEST_ASSERT_EQUAL(0, running_motors());
    TEST_ASSERT_EQUAL(20000, frame_us);
    while (running_motors() == 0) {             /* 第一顆最晚在 SERVO_START_MS 啟動 */
        TEST_ASSERT_LESS_THAN(SERVO_START_MS, waited);
        run_ms(1);
        waited++;
    }
    for (n = 2; n <= MOTORS; n++) {
        run_ms(SERVO_START_MS - 1);
        TEST_ASSERT_EQUAL(n - 1, running_motors());
        run_ms(1);
        TEST_ASSERT_EQUAL(n, running_motors());
    }
}

static void no_dispensing_until_all_motors_started(void)
{
    servo_init();
    while (running_motors() < MOTORS) {
        TEST_ASSERT_EQUAL(1, servo_busy(0));
        TEST_ASSERT_EQUAL(0, servo_dispense(0));
        run_ms(SERVO_START_MS / 2);
    }
    TEST_ASSERT_EQUAL(0, servo_busy(0));
    TEST_ASSERT_EQUAL(1, servo_dispense(0));
}

static void all_motors_rest_after_start(void)
{
    unsigned char m, slot;
    for (m = 0; m < MOTORS; m++) {
        TEST_ASSERT_UINT_WITHIN((SERVO_MAX_US - SERVO_MIN_US) / 2,
                                (SERVO_MAX_US + SERVO_MIN_US) / 2, rest_us[m]);
    }
    for (slot = 0; slot < 4; slot++) TEST_ASSERT_EQUAL(0, servo_busy(slot));
    TEST_ASSERT_EQUAL(0, servo_is_busy());
}

static void init_leaves_other_port_pins_alone(void)
{
    LATA = TRISA = 0xFF;                /* RA4 是確認鍵 */
    LATC = TRISC = 0xFF;                /* RC6、RC7 是藍牙 */
    servo_init();
    TEST_ASSERT_EQUAL_HEX8(0xF0, LATA);
    TEST_ASSERT_EQUAL_HEX8(0xF0, TRISA);
    TEST_ASSERT_EQUAL_HEX8(0xF0, LATC);
    TEST_ASSERT_EQUAL_HEX8(0xF0, TRISC);
}

static void frame_stays_20_ms_for_any_width(void)
{
    servo_set(0, SERVO_MIN_US);
    servo_set(7, SERVO_MAX_US);
    measure_frame();
    TEST_ASSERT_EQUAL(20000, frame_us);
}

static void only_one_pin_is_high_at_a_time(void)
{
    unsigned char i;
    for (i = 0; i < 2 * MOTORS; i++) {
        servo_isr();
        TEST_ASSERT_EQUAL_HEX8(i % 2 == 0 ? 1u << (i / 2) : 0, high_pins());
    }
}

static void set_clamps_width_and_ignores_bad_motor(void)
{
    servo_set(0, SERVO_MIN_US - 1);
    servo_set(7, SERVO_MAX_US + 1);
    measure_frame();
    TEST_ASSERT_EQUAL(SERVO_MIN_US, width_us[0]);
    TEST_ASSERT_EQUAL(SERVO_MAX_US, width_us[7]);

    setUp();
    servo_set(MOTORS, 1234);
    TEST_ASSERT_EQUAL_HEX8(0, moved());
}

/* 前擋門 OPEN -> 前擋門 CLOSED -> 後擋門 CLOSED -> 後擋門 OPEN */
static void dispense_moves_front_then_rear_gate(void)
{
    unsigned char slot;
    for (slot = 0; slot < 4; slot++) {
        setUp();
        TEST_ASSERT_EQUAL(1, servo_dispense(slot));
        TEST_ASSERT_EQUAL_HEX8(FRONT(slot), moved());
        run_ms(SERVO_OPEN_MS - 1);
        TEST_ASSERT_EQUAL_HEX8(FRONT(slot), moved());

        run_ms(1);
        TEST_ASSERT_EQUAL_HEX8(0, moved());
        run_ms(SERVO_CLOSE_MS - 1);
        TEST_ASSERT_EQUAL_HEX8(0, moved());

        run_ms(1);
        TEST_ASSERT_EQUAL_HEX8(REAR(slot), moved());
        run_ms(SERVO_REAR_MS - 1);
        TEST_ASSERT_EQUAL_HEX8(REAR(slot), moved());

        run_ms(1);
        TEST_ASSERT_EQUAL_HEX8(0, moved());
        run_ms(SERVO_RELEASE_MS - 1);
        TEST_ASSERT_EQUAL(1, servo_busy(slot));     /* 還在等後擋門到位 */
        TEST_ASSERT_EQUAL(1, servo_is_busy());

        run_ms(1);
        TEST_ASSERT_EQUAL(0, servo_busy(slot));
        TEST_ASSERT_EQUAL(0, servo_is_busy());
    }
}

static void dispense_refuses_busy_or_bad_slot(void)
{
    TEST_ASSERT_EQUAL(1, servo_dispense(0));
    TEST_ASSERT_EQUAL(0, servo_dispense(0));
    TEST_ASSERT_EQUAL(1, servo_busy(0));
    TEST_ASSERT_EQUAL(0, servo_busy(1));
    TEST_ASSERT_EQUAL(0, servo_dispense(4));
    TEST_ASSERT_EQUAL(0, servo_busy(4));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(motors_start_one_at_a_time);
    RUN_TEST(no_dispensing_until_all_motors_started);
    RUN_TEST(all_motors_rest_after_start);
    RUN_TEST(init_leaves_other_port_pins_alone);
    RUN_TEST(frame_stays_20_ms_for_any_width);
    RUN_TEST(only_one_pin_is_high_at_a_time);
    RUN_TEST(set_clamps_width_and_ignores_bad_motor);
    RUN_TEST(dispense_moves_front_then_rear_gate);
    RUN_TEST(dispense_refuses_busy_or_bad_slot);
    return UNITY_END();
}
