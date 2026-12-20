/*
 * test_lcd.c - LCD 送出的指令與畫面內容
 *
 * 用一個很小的 HD44780 模型接收 lcd.c 送出的資料：lcd.c 在 E 拉高時會呼叫
 * __delay_us(1)，這時 RD0~RD3 就是要給 LCD 的 4 位元。
 * 沒有檢查延遲夠不夠長，時序要在板子上確認。
 */
#include <string.h>
#include <xc.h>
#include "unity.h"
#include "lcd.h"

static unsigned char nibbles[256];      /* 收到的 4 位元資料，bit 4 = RS */
static int           nibble_count;

/* 取代真正的延遲：E 是高電位時記下資料 */
void fake_delay_us(unsigned long us)
{
    (void)us;
    if (LATDbits.LATD5 && nibble_count < (int)sizeof nibbles) {
        nibbles[nibble_count++] = LATD & 0x1F;
    }
}

/* 從 nibbles[i] 開始的兩筆合成一個位元組 */
static unsigned char byte_at(int i)
{
    return (unsigned char)((nibbles[i] & 0x0F) << 4 | (nibbles[i + 1] & 0x0F));
}

static char screen[2][17];              /* LCD 上看到的字 */

/* 呼叫 lcd_show() 並把收到的資料畫到 screen 上 */
static void show(const char *line1, const char *line2)
{
    int i;
    unsigned char addr = 0;
    nibble_count = 0;
    lcd_show(line1, line2);
    TEST_ASSERT_EQUAL(0, nibble_count % 2);
    for (i = 0; i + 1 < nibble_count; i += 2) {
        unsigned char b = byte_at(i);
        if ((nibbles[i] & 0x10) == 0) {
            TEST_ASSERT_TRUE(b & 0x80);         /* 只應該有移動游標的指令 */
            addr = b & 0x7F;
        } else {
            unsigned char row = addr >= 0x40, col = addr & 0x3F;
            TEST_ASSERT_TRUE(col < 16);         /* 不能寫到畫面外 */
            screen[row][col] = (char)b;
            addr++;
        }
    }
}

void setUp(void)
{
    lcd_init();
    memset(screen, 0, sizeof screen);
}

void tearDown(void) {}

static void init_switches_to_4_bit_then_configures(void)
{
    static const unsigned char expected[] = {
        0x3, 0x3, 0x3, 0x2,             /* 回到 8-bit 再切成 4-bit */
        0x2, 0x8,  0x0, 0xC,  0x0, 0x6,  0x0, 0x1
    };
    nibble_count = 0;
    lcd_init();
    TEST_ASSERT_EQUAL(sizeof expected, nibble_count);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(expected, nibbles, sizeof expected);
}

static void init_leaves_rd6_rd7_alone(void)
{
    LATD = 0xFF;
    TRISD = 0xFF;
    lcd_init();
    TEST_ASSERT_EQUAL_HEX8(0xC0, LATD & 0xC0);
    TEST_ASSERT_EQUAL_HEX8(0xC0, TRISD);
}

static void short_lines_are_padded_with_spaces(void)
{
    show("Cash $10", "");
    TEST_ASSERT_EQUAL_STRING("Cash $10        ", screen[0]);
    TEST_ASSERT_EQUAL_STRING("                ", screen[1]);
}

static void new_text_covers_old_text(void)
{
    show("Not enough money", "Choose another");
    show("Busy", "Try again");
    TEST_ASSERT_EQUAL_STRING("Busy            ", screen[0]);
    TEST_ASSERT_EQUAL_STRING("Try again       ", screen[1]);
}

static void long_lines_are_cut_at_16(void)
{
    show("0123456789ABCDEFGHI", "abcdefghijklmnopqrs");
    TEST_ASSERT_EQUAL_STRING("0123456789ABCDEF", screen[0]);
    TEST_ASSERT_EQUAL_STRING("abcdefghijklmnop", screen[1]);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(init_switches_to_4_bit_then_configures);
    RUN_TEST(init_leaves_rd6_rd7_alone);
    RUN_TEST(short_lines_are_padded_with_spaces);
    RUN_TEST(new_text_covers_old_text);
    RUN_TEST(long_lines_are_cut_at_16);
    return UNITY_END();
}
