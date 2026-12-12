/*
 * test_machine.c - 販賣機狀態機：付款、逾時、登入、出貨
 *
 * 計時、按鈕、投幣、伺服馬達用真正的模組，LCD、藍牙、帳戶用這個檔案裡的假版本，
 * 所以帳戶改成 EEPROM、藍牙寫好之後，這裡的測試不用改。
 * 只檢查客人看得到的結果（畫面、金額、哪個貨道在出貨），不看 machine.c 的內部變數。
 *
 * 時間只在兩次 machine_step() 之間前進。
 */
#include <stdio.h>
#include <xc.h>
#include "unity.h"
#include "clock.h"
#include "account.h"
#include "bt.h"
#include "button.h"
#include "lcd.h"
#include "machine.h"
#include "sensor.h"
#include "servo.h"

#define OK_BUTTON    5
#define DEBOUNCE_MS  30
#define LOCKOUT_MS   100
#define DISPENSE_MS  (SERVO_REAR_MS + SERVO_OPEN_MS + SERVO_CLOSE_MS + SERVO_RELEASE_MS)

/* ---- 假的 LCD：記下目前畫面，跟真的一樣每行最多 16 字 ---- */
static char line1[17], line2[17];

void lcd_show(const char *l1, const char *l2)
{
    snprintf(line1, sizeof line1, "%s", l1);
    snprintf(line2, sizeof line2, "%s", l2);
}

/* ---- 假的藍牙：測試設成 1 代表有一個事件，讀走就清掉 ---- */
static unsigned char login_pending, logout_pending;

unsigned char bt_login_event(void)
{
    unsigned char e = login_pending;
    login_pending = 0;
    return e;
}

unsigned char bt_logout_event(void)
{
    unsigned char e = logout_pending;
    logout_pending = 0;
    return e;
}

void bt_task(void) {}

unsigned char bt_buy_event(void) { return 0; }
unsigned char bt_balance_event(void) { return 0; }
void bt_send(const char *s) { (void)s; }

/* ---- 假的帳戶：餘額放 RAM，並記錄登出幾次 ---- */
static unsigned int balance, logout_count;

unsigned int account_balance(void) { return balance; }
void account_logout(void) { logout_count++; }

unsigned char account_add(unsigned int amount)
{
    balance += amount;
    return 1;
}

unsigned char account_deduct(unsigned int amount)
{
    if (balance < amount) return 0;
    balance -= amount;
    return 1;
}

/* ---- 操作 ---- */

/* 每 1 ms 跑一圈主迴圈，共 ms 圈 */
static void run_ms(unsigned long ms)
{
    while (ms--) {
        advance_ms(1);
        machine_step();
    }
}

/* 設定第 b 顆按鈕的腳位：按下是 1，放開是 0 */
static void set_button(unsigned char b, unsigned char pressed)
{
    unsigned char level = pressed;
    if (b == 1) PORTBbits.RB2 = level;
    if (b == 2) PORTBbits.RB3 = level;
    if (b == 3) PORTBbits.RB4 = level;
    if (b == 4) PORTBbits.RB5 = level;
    if (b == OK_BUTTON) PORTAbits.RA4 = level;
}

/* 按一下按鈕；返回時狀態機剛好在這 1 ms 處理完這次按鍵 */
static void press(unsigned char b)
{
    run_ms(DEBOUNCE_MS + 1);            /* 確定上一次已經放開 */
    set_button(b, 1);
    run_ms(DEBOUNCE_MS + 1);
    set_button(b, 0);
}

/* RB0 出現一次下降緣：INT0 有開才會進中斷 */
static void coin_edge(void)
{
    INTCONbits.INT0IF = 1;
    if (INTCONbits.INT0IE) sensor_int0_isr();
}

/* 投一枚硬幣；返回時狀態機剛好在這 1 ms 處理完 */
static void insert_coin(void)
{
    run_ms(LOCKOUT_MS + 1);             /* 確定上一枚的鎖定已經結束 */
    coin_edge();
    run_ms(1);
}

/* ---- 檢查 ---- */

#define ASSERT_SCREEN(l1, l2) do {          \
    TEST_ASSERT_EQUAL_STRING(l1, line1);    \
    TEST_ASSERT_EQUAL_STRING(l2, line2);    \
} while (0)

/* 剛開機的狀態，沒有按鈕按著、沒有剩下的硬幣或事件 */
void setUp(void)
{
    unsigned char b;
    for (b = 1; b <= OK_BUTTON; b++) set_button(b, 0);
    buttons_init();
    servo_init();
    machine_init();
    run_ms(8 * SERVO_START_MS);         /* 等馬達都啟動，按鈕和投幣模組也回到穩定狀態 */
    sensor_init();

    login_pending = logout_pending = 0;
    balance = logout_count = 0;
    machine_init();
}

void tearDown(void) {}

/* ---- 開機 ---- */

static void power_on_asks_for_coin_or_login(void)
{
    ASSERT_SCREEN("Insert coin", "or BT login");
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(power_on_asks_for_coin_or_login);
    return UNITY_END();
}
