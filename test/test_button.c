/* test_button.c - 按鈕防彈跳、按一下只回報一次 */
#include <xc.h>
#include "unity.h"
#include "clock.h"
#include "button.h"

#define DEBOUNCE_MS 30

/* 設定第 b 顆按鈕（1~5）的腳位：按下是 1，放開是 0 */
static void set_button(unsigned char b, unsigned char pressed)
{
    unsigned char level = pressed;
    if (b == 1) PORTBbits.RB2 = level;
    if (b == 2) PORTBbits.RB3 = level;
    if (b == 3) PORTBbits.RB4 = level;
    if (b == 4) PORTBbits.RB5 = level;
    if (b == 5) PORTAbits.RA4 = level;
}

/* 改變第 b 顆按鈕並等到穩定，回傳 read_button() 的結果；穩定前必須回傳 0 */
static unsigned char change(unsigned char b, unsigned char pressed)
{
    set_button(b, pressed);
    TEST_ASSERT_EQUAL(0, read_button());
    advance_ms(DEBOUNCE_MS);
    return read_button();
}

/* 全部放開並等到穩定 */
void setUp(void)
{
    unsigned char b;
    buttons_init();
    for (b = 1; b <= 5; b++) set_button(b, 0);
    (void)read_button();
    advance_ms(DEBOUNCE_MS);
    (void)read_button();
}

void tearDown(void) {}

static void nothing_pressed_returns_0(void)
{
    advance_ms(1000);
    TEST_ASSERT_EQUAL(0, read_button());
}

static void each_pin_reports_its_number(void)
{
    unsigned char b;
    for (b = 1; b <= 5; b++) {
        setUp();                    /* 每顆按鈕都從全部放開開始 */
        set_button(b, 1);
        TEST_ASSERT_EQUAL(0, read_button());
        advance_ms(DEBOUNCE_MS);
        TEST_ASSERT_EQUAL(b, read_button());
    }
}

static void not_reported_before_30_ms(void)
{
    set_button(1, 1);
    (void)read_button();
    advance_ms(DEBOUNCE_MS - 1);
    TEST_ASSERT_EQUAL(0, read_button());
    advance_ms(1);
    TEST_ASSERT_EQUAL(1, read_button());
}

static void bounce_restarts_the_30_ms(void)
{
    set_button(1, 1);
    (void)read_button();
    advance_ms(20);
    set_button(1, 0);               /* 彈開一下 */
    (void)read_button();
    advance_ms(1);
    set_button(1, 1);
    (void)read_button();
    advance_ms(DEBOUNCE_MS - 1);
    TEST_ASSERT_EQUAL(0, read_button());
    advance_ms(1);
    TEST_ASSERT_EQUAL(1, read_button());
}

static void holding_reports_only_once(void)
{
    int i;
    set_button(3, 1);
    (void)read_button();
    advance_ms(DEBOUNCE_MS);
    TEST_ASSERT_EQUAL(3, read_button());
    for (i = 0; i < 100; i++) {
        advance_ms(10);
        TEST_ASSERT_EQUAL(0, read_button());
    }
}

static void release_is_silent_and_allows_next_press(void)
{
    set_button(2, 1);
    (void)read_button();
    advance_ms(DEBOUNCE_MS);
    TEST_ASSERT_EQUAL(2, read_button());

    set_button(2, 0);
    (void)read_button();
    advance_ms(DEBOUNCE_MS);
    TEST_ASSERT_EQUAL(0, read_button());

    set_button(2, 1);
    (void)read_button();
    advance_ms(DEBOUNCE_MS);
    TEST_ASSERT_EQUAL(2, read_button());
}

static void two_buttons_report_the_lowest(void)
{
    set_button(4, 1);
    set_button(2, 1);
    (void)read_button();
    advance_ms(DEBOUNCE_MS);
    TEST_ASSERT_EQUAL(2, read_button());
}

static void held_button_is_not_reported_again(void)
{
    TEST_ASSERT_EQUAL(5, change(5, 1));
    TEST_ASSERT_EQUAL(1, change(1, 1));
    TEST_ASSERT_EQUAL(0, change(1, 0));     /* 5 一直按著，不算新的一次 */
    TEST_ASSERT_EQUAL(0, change(5, 0));
}

static void held_button_does_not_block_others(void)
{
    TEST_ASSERT_EQUAL(1, change(1, 1));
    TEST_ASSERT_EQUAL(5, change(5, 1));
    TEST_ASSERT_EQUAL(0, change(5, 0));
    TEST_ASSERT_EQUAL(5, change(5, 1));     /* 1 還按著，5 放開再按算第二次 */
}

static void buttons_pressed_together_report_only_the_lowest(void)
{
    set_button(4, 1);
    (void)read_button();
    advance_ms(DEBOUNCE_MS - 1);            /* 相隔不到 30 ms 也算一起按 */
    TEST_ASSERT_EQUAL(2, change(2, 1));
    advance_ms(DEBOUNCE_MS);
    TEST_ASSERT_EQUAL(0, read_button());
    TEST_ASSERT_EQUAL(0, change(2, 0));     /* 4 被忽略，放開 2 也不會補報 */
    TEST_ASSERT_EQUAL(0, change(4, 0));
    TEST_ASSERT_EQUAL(4, change(4, 1));     /* 放開再按才算 */
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(nothing_pressed_returns_0);
    RUN_TEST(each_pin_reports_its_number);
    RUN_TEST(not_reported_before_30_ms);
    RUN_TEST(bounce_restarts_the_30_ms);
    RUN_TEST(holding_reports_only_once);
    RUN_TEST(release_is_silent_and_allows_next_press);
    RUN_TEST(two_buttons_report_the_lowest);
    RUN_TEST(held_button_is_not_reported_again);
    RUN_TEST(held_button_does_not_block_others);
    RUN_TEST(buttons_pressed_together_report_only_the_lowest);
    return UNITY_END();
}
