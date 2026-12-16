/*
 * test_bt.c - 藍牙指令：註冊、登入、購買、查餘額、登出、斷線
 *
 * bt.c 和 account.c 用真正的模組。收到的字從 bt_rx_isr() 送進去，
 * 回覆從 TXREG 一個位元組一個位元組讀出來；machine_is_busy() 由測試決定。
 */
#include <string.h>
#include <xc.h>
#include "unity.h"
#include "account.h"
#include "bt.h"

void fake_delay_us(unsigned long us) { (void)us; }

static unsigned char busy;
unsigned char machine_is_busy(void) { return busy; }

/* 手機送來一段文字：只放進接收緩衝，還沒處理 */
static void receive(const char *s)
{
    while (*s) {
        RCREG = (unsigned char)*s++;
        bt_rx_isr();
    }
}

/* 到目前為止排進去要回給手機的文字 */
static const char *replies(void)
{
    static char out[128];
    unsigned int n = 0;

    PIR1bits.TXIF = 1;
    for (;;) {
        TXREG = 0;
        bt_task();
        if (TXREG == 0 || n == sizeof out - 1) break;
        out[n++] = (char)TXREG;
    }
    PIR1bits.TXIF = 0;
    out[n] = '\0';
    return out;
}

/* 送一行指令、跑一次 bt_task()，回傳它的回覆 */
static const char *command(const char *line)
{
    receive(line);
    bt_task();
    return replies();
}

/* 目前登入的帳戶加錢 */
static void deposit(unsigned int amount)
{
    TEST_ASSERT_TRUE(account_add(amount));
}

/* 剛開機、EEPROM 是空的、沒有帳戶也沒有剩下的事件 */
void setUp(void)
{
    busy = 0;
    memset(fake_eeprom, 0xFF, sizeof fake_eeprom);
    (void)bt_login_event();
    (void)bt_buy_event();
    (void)bt_balance_event();
    bt_init();
    (void)replies();                    /* 開機時送給 HM-10 的 AT 指令 */
}

void tearDown(void) {}

/* ---- 註冊和登入 ---- */

static void register_creates_an_account_and_logs_in(void)
{
    TEST_ASSERT_EQUAL_STRING("OK,BAL=0\r\n", command("REG,AMY,1234\n"));
    TEST_ASSERT_EQUAL_STRING("AMY", account_name());
    TEST_ASSERT_TRUE(bt_login_event());
    TEST_ASSERT_TRUE(bt_balance_event());
}

static void register_refuses_a_taken_name(void)
{
    command("REG,AMY,1234\n");
    TEST_ASSERT_EQUAL_STRING("ERR,TAKEN\r\n", command("REG,AMY,5678\n"));
}

static void login_answers_the_balance(void)
{
    command("REG,AMY,1234\n");
    deposit(30);
    command("LOGOUT\n");
    (void)bt_login_event();
    TEST_ASSERT_EQUAL_STRING("OK,BAL=30\r\n", command("LOGIN,AMY,1234\n"));
    TEST_ASSERT_TRUE(account_is_logged_in());
    TEST_ASSERT_TRUE(bt_login_event());
}

static void login_with_a_wrong_pin_is_refused(void)
{
    command("REG,AMY,1234\n");
    command("LOGOUT\n");
    (void)bt_login_event();
    TEST_ASSERT_EQUAL_STRING("ERR\r\n", command("LOGIN,AMY,0000\n"));
    TEST_ASSERT_FALSE(account_is_logged_in());
    TEST_ASSERT_FALSE(bt_login_event());
}

static void commands_are_case_insensitive(void)
{
    TEST_ASSERT_EQUAL_STRING("OK,BAL=0\r\n", command("reg,amy,1234\r\n"));
}

/* ---- 購買 ---- */

static void buy_charges_and_reports_the_item(void)
{
    command("REG,AMY,1234\n");
    deposit(30);
    TEST_ASSERT_EQUAL_STRING("OK,BAL=10\r\n", command("BUY,1\n"));
    TEST_ASSERT_EQUAL(10, account_balance());
    TEST_ASSERT_EQUAL(1, bt_buy_event());
    TEST_ASSERT_EQUAL(0, bt_buy_event());       /* 只回報一次 */
}

static void buy_without_enough_money_is_refused(void)
{
    command("REG,AMY,1234\n");
    deposit(10);
    TEST_ASSERT_EQUAL_STRING("ERR\r\n", command("BUY,1\n"));
    TEST_ASSERT_EQUAL(10, account_balance());
    TEST_ASSERT_EQUAL(0, bt_buy_event());
}

static void buy_without_login_is_refused(void)
{
    TEST_ASSERT_EQUAL_STRING("ERR\r\n", command("BUY,3\n"));
    TEST_ASSERT_EQUAL(0, bt_buy_event());
}

static void buy_of_an_unknown_item_is_refused(void)
{
    command("REG,AMY,1234\n");
    deposit(30);
    TEST_ASSERT_EQUAL_STRING("ERR\r\n", command("BUY,5\n"));
    TEST_ASSERT_EQUAL(30, account_balance());
}

static void buy_while_dispensing_is_answered_busy(void)
{
    command("REG,AMY,1234\n");
    deposit(30);
    busy = 1;
    TEST_ASSERT_EQUAL_STRING("BUSY\r\n", command("BUY,3\n"));
    TEST_ASSERT_EQUAL(30, account_balance());
    TEST_ASSERT_EQUAL(0, bt_buy_event());
}

/* ---- 購買還沒被狀態機拿走之前，後面的指令要等 ---- */

static void second_buy_waits_and_is_answered_busy(void)
{
    command("REG,AMY,1234\n");
    deposit(20);
    TEST_ASSERT_EQUAL_STRING("OK,BAL=10\r\n", command("BUY,3\nBUY,3\n"));
    TEST_ASSERT_EQUAL(10, account_balance());

    TEST_ASSERT_EQUAL(3, bt_buy_event());
    busy = 1;                                   /* 狀態機拿走購買，開始出貨 */
    bt_task();
    TEST_ASSERT_EQUAL_STRING("BUSY\r\n", replies());
    TEST_ASSERT_EQUAL(10, account_balance());
    TEST_ASSERT_EQUAL(0, bt_buy_event());
}

static void logout_behind_a_buy_waits(void)
{
    command("REG,AMY,1234\n");
    deposit(10);
    TEST_ASSERT_EQUAL_STRING("OK,BAL=0\r\n", command("BUY,3\nLOGOUT\n"));
    TEST_ASSERT_TRUE(account_is_logged_in());   /* 要退款的話還退得回去 */

    TEST_ASSERT_EQUAL(3, bt_buy_event());
    deposit(10);                                /* 狀態機退款 */
    bt_task();
    TEST_ASSERT_EQUAL_STRING("OK\r\n", replies());
    TEST_ASSERT_FALSE(account_is_logged_in());
    command("LOGIN,AMY,1234\n");
    TEST_ASSERT_EQUAL(10, account_balance());
}

static void login_behind_a_buy_waits(void)
{
    command("REG,BOB,5678\n");
    command("REG,AMY,1234\n");
    deposit(10);
    TEST_ASSERT_EQUAL_STRING("OK,BAL=0\r\n", command("BUY,3\nLOGIN,BOB,5678\n"));
    TEST_ASSERT_EQUAL_STRING("AMY", account_name());

    TEST_ASSERT_EQUAL(3, bt_buy_event());
    deposit(10);                                /* 狀態機退款給買的人 */
    bt_task();
    TEST_ASSERT_EQUAL_STRING("OK,BAL=0\r\n", replies());
    TEST_ASSERT_EQUAL_STRING("BOB", account_name());
    TEST_ASSERT_EQUAL(0, account_balance());
    command("LOGIN,AMY,1234\n");
    TEST_ASSERT_EQUAL(10, account_balance());
}

/* ---- 查餘額、登出、斷線 ---- */

static void bal_answers_the_balance(void)
{
    command("REG,AMY,1234\n");
    deposit(70);
    TEST_ASSERT_EQUAL_STRING("OK,BAL=70\r\n", command("BAL\n"));
}

static void bal_without_login_is_refused(void)
{
    TEST_ASSERT_EQUAL_STRING("ERR\r\n", command("BAL\n"));
}

static void logout_logs_out(void)
{
    command("REG,AMY,1234\n");
    TEST_ASSERT_EQUAL_STRING("OK\r\n", command("LOGOUT\n"));
    TEST_ASSERT_FALSE(account_is_logged_in());
}

static void disconnect_logs_out_without_a_reply(void)
{
    command("REG,AMY,1234\n");
    TEST_ASSERT_EQUAL_STRING("", command("OK+LOST"));   /* HM-10 的訊息沒有換行 */
    TEST_ASSERT_FALSE(account_is_logged_in());
}

static void connect_message_is_not_part_of_the_next_command(void)
{
    TEST_ASSERT_EQUAL_STRING("OK,BAL=0\r\n", command("OK+CONNREG,AMY,1234\n"));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(register_creates_an_account_and_logs_in);
    RUN_TEST(register_refuses_a_taken_name);
    RUN_TEST(login_answers_the_balance);
    RUN_TEST(login_with_a_wrong_pin_is_refused);
    RUN_TEST(commands_are_case_insensitive);
    RUN_TEST(buy_charges_and_reports_the_item);
    RUN_TEST(buy_without_enough_money_is_refused);
    RUN_TEST(buy_without_login_is_refused);
    RUN_TEST(buy_of_an_unknown_item_is_refused);
    RUN_TEST(buy_while_dispensing_is_answered_busy);
    RUN_TEST(second_buy_waits_and_is_answered_busy);
    RUN_TEST(logout_behind_a_buy_waits);
    RUN_TEST(login_behind_a_buy_waits);
    RUN_TEST(bal_answers_the_balance);
    RUN_TEST(bal_without_login_is_refused);
    RUN_TEST(logout_logs_out);
    RUN_TEST(disconnect_logs_out_without_a_reply);
    RUN_TEST(connect_message_is_not_part_of_the_next_command);
    return UNITY_END();
}
