/*
 * test_machine.c - 販賣機狀態機：付款、逾時、登入、出貨
 *
 * 計時、按鈕、投幣、伺服馬達用真正的模組，LCD、藍牙、帳戶用這個檔案裡的假版本，
 * 所以帳戶改成 EEPROM、藍牙寫好之後，這裡的測試不用改。
 * 只檢查客人看得到的結果（畫面、金額、哪個貨道在出貨），不看 machine.c 的內部變數。
 *
 * 時間只在兩次 machine_step() 之間前進，除非測試設定 tick_mid_pass。
 */
#include <stdio.h>
#include <string.h>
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
static unsigned char login_pending;
static unsigned char tick_mid_pass;     /* 1 = 這一圈讀完時間之後，再多過 1 ms */

unsigned char bt_login_event(void)
{
    unsigned char e = login_pending;
    if (tick_mid_pass) advance_ms(1);   /* machine_step() 在處理按鈕前會呼叫這裡 */
    login_pending = 0;
    return e;
}

static unsigned char buy_pending, balance_pending;
static unsigned int bt_task_runs;
static char sent[32];                   /* 最後一次傳給手機的文字 */

void bt_task(void) { bt_task_runs++; }
void bt_send(const char *s) { snprintf(sent, sizeof sent, "%s", s); }

unsigned char bt_buy_event(void)
{
    unsigned char e = buy_pending;
    buy_pending = 0;
    return e;
}

unsigned char bt_balance_event(void)
{
    unsigned char e = balance_pending;
    balance_pending = 0;
    return e;
}

/* ---- 假的帳戶：餘額放 RAM，沒登入時不能動用，並記錄登出幾次 ---- */
static unsigned char logged_in;
static unsigned int balance, logout_count;

unsigned char account_is_logged_in(void) { return logged_in; }
static unsigned char accounts;
unsigned char account_count(void) { return accounts; }
unsigned int account_balance(void) { return logged_in ? balance : 0; }

void account_logout(void)
{
    logged_in = 0;
    logout_count++;
}

unsigned char account_add(unsigned int amount)
{
    if (!logged_in || amount == 0) return 0;
    if (amount > ACC_BAL_MAX - balance) return 0;
    balance += amount;
    return 1;
}

unsigned char account_deduct(unsigned int amount)
{
    if (!logged_in || balance < amount) return 0;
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

/* 擋住光束 ms 毫秒 */
static void block_beam(unsigned long ms)
{
    PORTBbits.RB1 = 0;
    run_ms(ms);
    PORTBbits.RB1 = 1;
}

/* 用指定的長度擋三下，中間隔 0.5 秒 */
static void beam_pattern(unsigned long first, unsigned long second, unsigned long third)
{
    block_beam(first);
    run_ms(500);
    block_beam(second);
    run_ms(500);
    block_beam(third);
    run_ms(500);
}

/* 長長短：從待機畫面打開管理者選單 */
static void open_admin(void)
{
    beam_pattern(1200, 1200, 200);
}

/* ---- 檢查 ---- */

#define ASSERT_SCREEN(l1, l2) do {          \
    TEST_ASSERT_EQUAL_STRING(l1, line1);    \
    TEST_ASSERT_EQUAL_STRING(l2, line2);    \
} while (0)

#define ASSERT_ADMIN_MENU()  ASSERT_SCREEN("1 Sales 2 Stock", "3 Account 4 Exit")

/* 正在出貨的貨道，bit 0~3 = 貨道 1~4 */
static unsigned char busy_slots(void)
{
    unsigned char i, mask = 0;
    for (i = 0; i < 4; i++) {
        if (servo_busy(i)) mask |= 1u << i;
    }
    return mask;
}

/* 選商品並按確認 */
static void buy(unsigned char item)
{
    press(item);
    press(OK_BUTTON);
}

/* 出貨跑完，返回時剛好顯示 Thank you! */
static void finish_dispensing(void)
{
    run_ms(DISPENSE_MS);
}

/* 等暫時訊息消失，回到主畫面 */
static void wait_notice(void)
{
    run_ms(NOTICE_SHOW_MS);
}

/* 等買完的 Thank you! 和後面的小遊戲都結束（最慢出現 GO、沒有反應），回到主畫面 */
static void wait_thanks(void)
{
    wait_notice();
    run_ms(GAME_WAIT_MAX_MS + GAME_GO_MS + GAME_RESULT_MS);
}

/* 等錯誤訊息消失，回到主畫面 */
static void wait_error(void)
{
    run_ms(ERROR_SHOW_MS);
}

/* bt.c 收到並處理完登入指令，狀態機還沒看到 */
static void phone_logs_in(void)
{
    logged_in = 1;
    login_pending = 1;
}

/* bt.c 收到並處理完登出指令或斷線，狀態機還沒看到 */
static void phone_logs_out(void)
{
    logged_in = 0;
}

/* 藍牙登入成功；返回時顯示 Login OK */
static void login(void)
{
    phone_logs_in();
    run_ms(1);
}

/* 手機登出或斷線；返回時顯示 Logged out */
static void logout(void)
{
    phone_logs_out();
    run_ms(1);
}

/* 剛開機的狀態，沒有按鈕按著、沒有剩下的硬幣或事件 */
void setUp(void)
{
    unsigned char b;
    for (b = 1; b <= OK_BUTTON; b++) set_button(b, 0);
    PORTBbits.RB1 = 1;                  /* 光束沒被擋住 */
    buttons_init();
    servo_init();
    machine_init();
    run_ms(8 * SERVO_START_MS);         /* 等馬達都啟動，按鈕和投幣模組也回到穩定狀態 */
    sensor_init();

    logged_in = login_pending = tick_mid_pass = 0;
    buy_pending = balance_pending = 0;
    balance = logout_count = accounts = 0;
    sent[0] = '\0';
    machine_init();
}

void tearDown(void) {}

/* ---- 開機 ---- */

static void power_on_asks_for_coin_or_login(void)
{
    ASSERT_SCREEN("Insert coin", "or BT login");
}

/* ---- 現金購買 ---- */

static void each_coin_adds_10(void)
{
    insert_coin();
    ASSERT_SCREEN("Cash $10", "Select item");
    insert_coin();
    ASSERT_SCREEN("Cash $20", "Select item");
}

static void selecting_shows_item_and_price(void)
{
    insert_coin();
    press(1);
    ASSERT_SCREEN("Item 1  $20", "Press OK");
    press(2);
    ASSERT_SCREEN("Item 2  $20", "Press OK");
    press(3);
    ASSERT_SCREEN("Item 3  $10", "Press OK");
    press(4);
    ASSERT_SCREEN("Item 4  $10", "Press OK");
    TEST_ASSERT_EQUAL_HEX8(0, busy_slots());        /* 還沒按確認，不能出貨 */
}

static void last_selection_before_ok_is_bought(void)
{
    insert_coin();
    insert_coin();
    press(3);
    buy(1);
    TEST_ASSERT_EQUAL_HEX8(1u << 0, busy_slots());
}

static void holding_ok_while_tapping_an_item_does_not_buy(void)
{
    insert_coin();
    set_button(OK_BUTTON, 1);
    run_ms(DEBOUNCE_MS + 1);
    press(3);
    run_ms(DEBOUNCE_MS + 1);                        /* 商品鍵放開了，確認鍵還按著 */
    ASSERT_SCREEN("Item 3  $10", "Press OK");
    TEST_ASSERT_EQUAL_HEX8(0, busy_slots());

    set_button(OK_BUTTON, 0);
    press(OK_BUTTON);                               /* 重新按確認才出貨，錢也還在 */
    TEST_ASSERT_EQUAL_HEX8(1u << 2, busy_slots());
}

static void ok_works_while_an_item_button_is_held(void)
{
    insert_coin();
    set_button(3, 1);
    run_ms(DEBOUNCE_MS + 1);
    press(OK_BUTTON);
    TEST_ASSERT_EQUAL_HEX8(1u << 2, busy_slots());
}

static void each_item_takes_its_price_and_runs_only_its_slot(void)
{
    static const char *const left[4] = {"Cash $10", "Cash $10", "Cash $20", "Cash $20"};
    unsigned char item;
    for (item = 1; item <= 4; item++) {
        setUp();
        insert_coin();
        insert_coin();
        insert_coin();
        buy(item);
        ASSERT_SCREEN("Dispensing...", "Please wait");
        TEST_ASSERT_EQUAL_HEX8(1u << (item - 1), busy_slots());
        finish_dispensing();
        ASSERT_SCREEN("Thank you!", "Take your item");
        TEST_ASSERT_EQUAL_HEX8(0, busy_slots());
        wait_thanks();
        ASSERT_SCREEN(left[item - 1], "Select item");
    }
}

static void remaining_credit_can_buy_again(void)
{
    insert_coin();
    insert_coin();
    buy(3);
    finish_dispensing();
    wait_thanks();
    buy(4);
    TEST_ASSERT_EQUAL_HEX8(1u << 3, busy_slots());
}

static void spending_all_credit_returns_to_idle(void)
{
    insert_coin();
    buy(3);
    finish_dispensing();
    wait_thanks();
    ASSERT_SCREEN("Insert coin", "or BT login");
}

/* ---- 不能買的情況 ---- */

static void not_enough_money_is_refused(void)
{
    insert_coin();
    buy(1);
    ASSERT_SCREEN("Not enough money", "Need $20");
    TEST_ASSERT_EQUAL_HEX8(0, busy_slots());
    wait_error();
    ASSERT_SCREEN("Cash $10", "Select item");       /* 沒扣錢，選擇已清除 */
}

static void sold_out_item_is_refused(void)
{
    int i;
    for (i = 0; i < 5; i++) {
        insert_coin();
        buy(3);
        TEST_ASSERT_EQUAL_HEX8(1u << 2, busy_slots());
        finish_dispensing();
        wait_thanks();
    }
    insert_coin();
    buy(3);
    ASSERT_SCREEN("Item 3 sold out", "Choose another");
    TEST_ASSERT_EQUAL_HEX8(0, busy_slots());
    wait_error();
    ASSERT_SCREEN("Cash $10", "Select item");

    buy(4);                                         /* 其他貨道不受影響 */
    TEST_ASSERT_EQUAL_HEX8(1u << 3, busy_slots());
}

static void each_slot_starts_with_its_own_stock(void)
{
    static const unsigned char full[4] = {3, 3, 5, 5};
    unsigned char item, n;
    for (item = 1; item <= 4; item++) {
        setUp();
        login();
        wait_notice();
        balance = 1000;
        for (n = 0; n < full[item - 1]; n++) {
            buy(item);
            TEST_ASSERT_EQUAL_HEX8(1u << (item - 1), busy_slots());
            finish_dispensing();
            wait_thanks();
        }
        buy(item);
        TEST_ASSERT_EQUAL_HEX8(0, busy_slots());
        TEST_ASSERT_EQUAL_STRING("Choose another", line2);
    }
}

static void ok_without_selection_does_nothing(void)
{
    insert_coin();
    press(OK_BUTTON);
    ASSERT_SCREEN("Cash $10", "Select item");
    TEST_ASSERT_EQUAL_HEX8(0, busy_slots());
}

static void buttons_are_ignored_while_a_message_shows(void)
{
    insert_coin();
    buy(1);
    press(3);
    ASSERT_SCREEN("Not enough money", "Need $20");
    wait_error();
    ASSERT_SCREEN("Cash $10", "Select item");       /* 剛剛按的不會事後才算 */
}

/* ---- 逾時 ---- */

/* 以前選擇時間可能比這一圈的 now 晚 1 ms，相減變成很大的數，選擇馬上被清掉 */
static void tick_during_the_pass_keeps_the_selection(void)
{
    insert_coin();
    tick_mid_pass = 1;
    press(3);
    ASSERT_SCREEN("Item 3  $10", "Press OK");
}

static void selection_clears_after_timeout(void)
{
    insert_coin();
    press(3);
    run_ms(SELECT_TIMEOUT_MS - 1);
    ASSERT_SCREEN("Item 3  $10", "Press OK");
    run_ms(1);
    ASSERT_SCREEN("Cash $10", "Select item");
}

static void selecting_again_restarts_the_selection_time(void)
{
    insert_coin();
    press(3);
    run_ms(SELECT_TIMEOUT_MS - 1000);
    press(4);
    run_ms(SELECT_TIMEOUT_MS - 1);
    ASSERT_SCREEN("Item 4  $10", "Press OK");
    run_ms(1);
    ASSERT_SCREEN("Cash $10", "Select item");
}

static void idle_cash_returns_to_idle_and_keeps_credit(void)
{
    insert_coin();
    run_ms(IDLE_TIMEOUT_MS - 1);
    ASSERT_SCREEN("Cash $10", "Select item");
    run_ms(1);
    ASSERT_SCREEN("Insert coin", "Credit $10");
}

static void coin_restarts_the_idle_time(void)
{
    insert_coin();
    run_ms(IDLE_TIMEOUT_MS - 1000);
    insert_coin();
    run_ms(IDLE_TIMEOUT_MS - 1);
    ASSERT_SCREEN("Cash $20", "Select item");
    run_ms(1);
    ASSERT_SCREEN("Insert coin", "Credit $20");
}

static void button_restarts_the_idle_time(void)
{
    insert_coin();
    run_ms(IDLE_TIMEOUT_MS - 1000);
    press(3);
    run_ms(IDLE_TIMEOUT_MS - 1);
    ASSERT_SCREEN("Cash $10", "Select item");
    run_ms(1);
    ASSERT_SCREEN("Insert coin", "Credit $10");
}

static void button_resumes_with_kept_credit_without_selecting(void)
{
    insert_coin();
    run_ms(IDLE_TIMEOUT_MS);
    press(3);
    ASSERT_SCREEN("Cash $10", "Select item");
}

static void coin_adds_to_kept_credit(void)
{
    insert_coin();
    run_ms(IDLE_TIMEOUT_MS);
    insert_coin();
    ASSERT_SCREEN("Cash $20", "Select item");
}

static void button_without_credit_stays_idle(void)
{
    press(3);
    ASSERT_SCREEN("Insert coin", "or BT login");
}

static void messages_disappear_after_their_time(void)
{
    insert_coin();
    buy(1);
    run_ms(ERROR_SHOW_MS - 1);
    ASSERT_SCREEN("Not enough money", "Need $20");
    run_ms(1);
    ASSERT_SCREEN("Cash $10", "Select item");

    buy(3);
    finish_dispensing();
    run_ms(NOTICE_SHOW_MS - 1);
    ASSERT_SCREEN("Thank you!", "Take your item");
    run_ms(1);
    ASSERT_SCREEN("Bonus game!", "Block beam on GO");
}

static void coin_during_a_message_counts_without_hiding_it(void)
{
    insert_coin();
    buy(1);
    insert_coin();
    ASSERT_SCREEN("Not enough money", "Need $20");
    wait_error();
    ASSERT_SCREEN("Cash $20", "Select item");
}

/* ---- 帳戶 ---- */

static void login_shows_account_balance(void)
{
    balance = 50;
    login();
    ASSERT_SCREEN("Login OK", "");
    wait_notice();
    ASSERT_SCREEN("Account $50", "Select item");
}

static void login_from_cash_moves_credit_into_account(void)
{
    balance = 50;
    insert_coin();
    insert_coin();
    login();
    ASSERT_SCREEN("Login OK", "Saved $20");
    TEST_ASSERT_EQUAL(70, balance);
    logout();
    wait_notice();
    ASSERT_SCREEN("Insert coin", "or BT login");    /* 機器上不能還留著這筆錢 */
}

/* 逾時回到待機後，留在機器上的額度也會存進帳戶 */
static void login_from_idle_moves_kept_credit_into_account(void)
{
    balance = 50;
    insert_coin();
    run_ms(IDLE_TIMEOUT_MS);
    login();
    ASSERT_SCREEN("Login OK", "Saved $10");
    TEST_ASSERT_EQUAL(60, balance);
    logout();
    wait_notice();
    ASSERT_SCREEN("Insert coin", "or BT login");
}

static void coins_go_to_the_account_when_logged_in(void)
{
    login();
    wait_notice();
    insert_coin();
    ASSERT_SCREEN("Account $10", "Select item");
    TEST_ASSERT_EQUAL(10, balance);
}

static void purchase_takes_money_from_the_account(void)
{
    balance = 30;
    login();
    wait_notice();
    buy(1);
    TEST_ASSERT_EQUAL(10, balance);
    TEST_ASSERT_EQUAL_HEX8(1u << 0, busy_slots());
    finish_dispensing();
    ASSERT_SCREEN("Thank you!", "Take your item");
    wait_thanks();
    ASSERT_SCREEN("Account $10", "Select item");    /* 仍然是登入狀態 */
}

static void account_without_enough_money_is_refused(void)
{
    balance = 10;
    login();
    wait_notice();
    buy(1);
    ASSERT_SCREEN("Not enough money", "Need $20");
    TEST_ASSERT_EQUAL(10, balance);
    TEST_ASSERT_EQUAL_HEX8(0, busy_slots());
}

static void logout_returns_to_idle(void)
{
    login();
    wait_notice();
    logout();
    ASSERT_SCREEN("Logged out", "");
    TEST_ASSERT_EQUAL(1, logout_count);
    wait_notice();
    ASSERT_SCREEN("Insert coin", "or BT login");
}

static void idle_account_is_logged_out(void)
{
    login();
    run_ms(IDLE_TIMEOUT_MS - 1);
    ASSERT_SCREEN("Account $0", "Select item");
    TEST_ASSERT_EQUAL(0, logout_count);
    run_ms(1);
    ASSERT_SCREEN("Logged out", "");
    TEST_ASSERT_EQUAL(1, logout_count);
}

static void coin_restarts_the_account_idle_time(void)
{
    login();
    run_ms(IDLE_TIMEOUT_MS - 1000);
    insert_coin();
    run_ms(IDLE_TIMEOUT_MS - 1);
    TEST_ASSERT_EQUAL(0, logout_count);
    run_ms(1);
    TEST_ASSERT_EQUAL(1, logout_count);
}

static void button_restarts_the_account_idle_time(void)
{
    login();
    run_ms(IDLE_TIMEOUT_MS - 1000);
    press(3);
    run_ms(IDLE_TIMEOUT_MS - 1);
    TEST_ASSERT_EQUAL(0, logout_count);
    run_ms(1);
    TEST_ASSERT_EQUAL(1, logout_count);
}

static void account_selection_clears_after_timeout(void)
{
    login();
    wait_notice();
    press(3);
    run_ms(SELECT_TIMEOUT_MS - 1);
    ASSERT_SCREEN("Item 3  $10", "Press OK");
    run_ms(1);
    ASSERT_SCREEN("Account $0", "Select item");
}

static void logout_before_login_is_discarded(void)
{
    logout();                                       /* 還沒登入，例如手機剛斷線 */
    ASSERT_SCREEN("Insert coin", "or BT login");
    login();
    wait_notice();
    ASSERT_SCREEN("Account $0", "Select item");
    TEST_ASSERT_EQUAL(0, logout_count);
}

static void repeated_login_does_not_log_in_again_after_logout(void)
{
    login();
    wait_notice();
    login();
    ASSERT_SCREEN("Account $0", "Select item");
    logout();
    wait_notice();
    ASSERT_SCREEN("Insert coin", "or BT login");
}

/* ---- 手機購買 ---- */

/* 手機送出 BUY：bt.c 先扣款，再通知狀態機出貨 */
static void phone_buy(unsigned char item, unsigned int price)
{
    balance -= price;
    buy_pending = item;
    balance_pending = 1;
    run_ms(1);
}

static void phone_purchase_is_dispensed_without_paying_again(void)
{
    balance = 50;
    login();
    wait_notice();
    phone_buy(1, 20);
    ASSERT_SCREEN("Dispensing...", "Please wait");
    TEST_ASSERT_EQUAL_HEX8(1u << 0, busy_slots());
    finish_dispensing();
    ASSERT_SCREEN("Thank you!", "Take your item");
    wait_thanks();
    ASSERT_SCREEN("Account $30", "Select item");
    TEST_ASSERT_EQUAL_STRING("", sent);             /* 沒有退款 */
}

static void sold_out_phone_purchase_is_refunded(void)
{
    unsigned char i;
    balance = 100;
    login();
    wait_notice();
    for (i = 0; i < 5; i++) {
        phone_buy(3, 10);
        finish_dispensing();
        wait_thanks();
    }
    phone_buy(3, 10);
    ASSERT_SCREEN("Sold out", "Refunded");
    TEST_ASSERT_EQUAL_HEX8(0, busy_slots());
    TEST_ASSERT_EQUAL(50, balance);
    TEST_ASSERT_EQUAL_STRING("REFUND,BAL=50\r\n", sent);
    wait_error();
    ASSERT_SCREEN("Account $50", "Select item");
    TEST_ASSERT_EQUAL(0, logout_count);
}

static void phone_purchase_restarts_the_idle_time(void)
{
    balance = 50;
    login();
    run_ms(IDLE_TIMEOUT_MS - 1000);
    phone_buy(3, 10);
    finish_dispensing();
    run_ms(1);                          /* 餘額通知等到出貨完成後才處理 */
    run_ms(IDLE_TIMEOUT_MS - 1);
    TEST_ASSERT_EQUAL(0, logout_count);
    run_ms(1);
    TEST_ASSERT_EQUAL(1, logout_count);
}

static void balance_change_redraws_and_restarts_the_idle_time(void)
{
    login();
    run_ms(IDLE_TIMEOUT_MS - 1000);
    balance = 70;
    balance_pending = 1;
    run_ms(1);
    ASSERT_SCREEN("Account $70", "Select item");
    run_ms(IDLE_TIMEOUT_MS - 1);
    TEST_ASSERT_EQUAL(0, logout_count);
    run_ms(1);
    TEST_ASSERT_EQUAL(1, logout_count);
}

static void phone_commands_are_read_while_dispensing(void)
{
    unsigned int before;
    insert_coin();
    buy(3);
    before = bt_task_runs;
    run_ms(10);
    TEST_ASSERT_EQUAL(before + 10, bt_task_runs);
}

/* ---- 開機時馬達還沒全部啟動 ---- */

static void purchases_during_start_up_take_no_money(void)
{
    insert_coin();
    servo_init();                                   /* 馬達重新開始逐顆啟動 */
    buy(3);
    ASSERT_SCREEN("Busy", "Try again");
    wait_error();
    ASSERT_SCREEN("Cash $10", "Select item");

    login();
    wait_notice();
    TEST_ASSERT_EQUAL(10, balance);
    servo_init();
    phone_buy(3, 10);
    ASSERT_SCREEN("Busy", "Refunded");
    TEST_ASSERT_EQUAL(10, balance);
    TEST_ASSERT_EQUAL_STRING("REFUND,BAL=10\r\n", sent);
}

/* ---- 出貨中：硬幣、按鈕、藍牙事件都等出貨完成才處理 ---- */

static void busy_only_while_dispensing(void)
{
    TEST_ASSERT_EQUAL(0, machine_is_busy());
    insert_coin();
    TEST_ASSERT_EQUAL(0, machine_is_busy());
    buy(3);
    TEST_ASSERT_EQUAL(1, machine_is_busy());
    run_ms(DISPENSE_MS - 1);
    TEST_ASSERT_EQUAL(1, machine_is_busy());
    ASSERT_SCREEN("Dispensing...", "Please wait");
    run_ms(1);
    TEST_ASSERT_EQUAL(0, machine_is_busy());
}

static void buttons_while_dispensing_do_not_buy_again(void)
{
    insert_coin();
    insert_coin();
    buy(3);
    buy(4);
    ASSERT_SCREEN("Dispensing...", "Please wait");
    TEST_ASSERT_EQUAL_HEX8(1u << 2, busy_slots());
    finish_dispensing();
    wait_thanks();
    ASSERT_SCREEN("Cash $10", "Select item");
}

/* 已知限制：出貨中 INT0 不會重新打開，所以只有第一枚會算，第二枚會漏掉（見 sensor.c） */
static void only_first_coin_counts_while_dispensing(void)
{
    insert_coin();
    buy(3);
    coin_edge();
    run_ms(2 * LOCKOUT_MS);
    coin_edge();
    ASSERT_SCREEN("Dispensing...", "Please wait");
    finish_dispensing();
    wait_thanks();
    ASSERT_SCREEN("Cash $10", "Select item");
}

static void login_waits_until_dispensing_ends(void)
{
    insert_coin();
    insert_coin();
    buy(3);
    phone_logs_in();
    run_ms(DISPENSE_MS - 1);
    ASSERT_SCREEN("Dispensing...", "Please wait");
    TEST_ASSERT_EQUAL(0, balance);
    run_ms(2);
    ASSERT_SCREEN("Login OK", "Saved $10");
    TEST_ASSERT_EQUAL(10, balance);
}

static void logout_waits_until_dispensing_ends(void)
{
    balance = 10;
    login();
    wait_notice();
    buy(3);
    phone_logs_out();
    run_ms(DISPENSE_MS - 1);
    ASSERT_SCREEN("Dispensing...", "Please wait");
    TEST_ASSERT_EQUAL(0, logout_count);
    run_ms(2);
    ASSERT_SCREEN("Logged out", "");
    TEST_ASSERT_EQUAL(1, logout_count);
}

/* ---- 同時發生時錢不能不見 ---- */

static void coin_and_login_during_a_cash_purchase(void)
{
    insert_coin();
    insert_coin();
    buy(3);
    coin_edge();
    phone_logs_in();
    finish_dispensing();
    run_ms(1);
    TEST_ASSERT_EQUAL(20, balance);
    ASSERT_SCREEN("Login OK", "Saved $20");
}

static void coin_and_logout_together(void)
{
    login();
    wait_notice();
    coin_edge();
    logout();
    wait_notice();
    ASSERT_SCREEN("Insert coin", "Credit $10");
}

static void coin_and_phone_purchase_together(void)
{
    balance = 10;
    login();
    wait_notice();
    coin_edge();
    phone_buy(3, 10);
    TEST_ASSERT_EQUAL_HEX8(1u << 2, busy_slots());
    finish_dispensing();
    TEST_ASSERT_EQUAL(10, balance);
}

/* ---- 帳戶裝不下的錢留在機器上 ---- */

static void credit_that_does_not_fit_stays_from_cash(void)
{
    balance = 9990;
    insert_coin();
    login();
    ASSERT_SCREEN("Login OK", "Account full");
    TEST_ASSERT_EQUAL(9990, balance);
    logout();
    wait_notice();
    ASSERT_SCREEN("Insert coin", "Credit $10");
}

static void credit_that_does_not_fit_stays_from_idle(void)
{
    balance = 9990;
    insert_coin();
    run_ms(IDLE_TIMEOUT_MS);
    login();
    ASSERT_SCREEN("Login OK", "Account full");
    TEST_ASSERT_EQUAL(9990, balance);
    logout();
    wait_notice();
    ASSERT_SCREEN("Insert coin", "Credit $10");
}

static void coin_that_does_not_fit_stays(void)
{
    balance = 9990;
    login();
    wait_notice();
    insert_coin();
    ASSERT_SCREEN("Account full", "Credit $10");
    TEST_ASSERT_EQUAL(9990, balance);
    logout();
    wait_notice();
    ASSERT_SCREEN("Insert coin", "Credit $10");
}

static void refund_that_does_not_fit_stays(void)
{
    balance = 9999;
    login();
    wait_notice();
    servo_init();                                   /* 馬達還沒啟動，購買會退款 */
    buy_pending = 3;                                /* 扣款後帳戶又被補滿 */
    run_ms(1);
    ASSERT_SCREEN("Busy", "Refunded");
    TEST_ASSERT_EQUAL(9999, balance);
    logout();
    wait_notice();
    ASSERT_SCREEN("Insert coin", "Credit $10");
}

/* ---- 換人登入 ---- */

static void new_login_clears_the_selection(void)
{
    balance = 30;
    login();
    wait_notice();
    press(3);
    ASSERT_SCREEN("Item 3  $10", "Press OK");

    balance = 50;                       /* 換成另一個帳戶登入，bt.c 同時會有餘額事件 */
    phone_logs_in();
    balance_pending = 1;
    run_ms(1);
    press(OK_BUTTON);
    TEST_ASSERT_EQUAL_HEX8(0, busy_slots());
    TEST_ASSERT_EQUAL(50, balance);
    ASSERT_SCREEN("Account $50", "Select item");
}

/* ---- 出貨中手機連上又斷線，或斷線又連上 ---- */

static void login_and_disconnect_during_a_cash_purchase(void)
{
    insert_coin();
    insert_coin();
    buy(3);
    phone_logs_in();
    phone_logs_out();
    finish_dispensing();
    run_ms(1);
    wait_thanks();
    ASSERT_SCREEN("Cash $10", "Select item");
    TEST_ASSERT_EQUAL(0, balance);
}

static void reconnecting_during_an_account_purchase(void)
{
    balance = 30;
    login();
    wait_notice();
    buy(3);
    phone_logs_out();
    phone_logs_in();
    finish_dispensing();
    run_ms(1);
    TEST_ASSERT_TRUE(logged_in);
    TEST_ASSERT_EQUAL(0, logout_count);
    wait_notice();
    ASSERT_SCREEN("Account $20", "Select item");
}

/* ---- 管理者模式：進入和離開 ---- */

static void beam_pattern_opens_the_admin_menu(void)
{
    open_admin();
    ASSERT_ADMIN_MENU();
}

static void beam_pattern_limits(void)
{
    static const struct { unsigned int first, second, third; unsigned char opens; } c[] = {
        {1000, 1000, 400, 1},
        { 999, 1000, 400, 0},
        {1000,  999, 400, 0},
        {1000, 1000, 401, 0},
        {1200,  700, 200, 0},
        { 200, 1200, 200, 0},
    };
    unsigned char i;
    for (i = 0; i < sizeof c / sizeof c[0]; i++) {
        setUp();
        beam_pattern(c[i].first, c[i].second, c[i].third);
        TEST_ASSERT_EQUAL_STRING_MESSAGE(c[i].opens ? "1 Sales 2 Stock" : "Insert coin", line1,
                                         c[i].opens ? "should open" : "should stay closed");
    }
}

static void beam_gap_just_under_2_s_is_accepted(void)
{
    block_beam(1200);
    run_ms(1999);
    block_beam(1200);
    run_ms(1999);
    block_beam(200);
    run_ms(500);
    ASSERT_ADMIN_MENU();
}

static void long_beam_gap_restarts_the_pattern(void)
{
    block_beam(1200);
    run_ms(500);
    block_beam(1200);
    run_ms(2000);
    block_beam(200);
    run_ms(500);
    ASSERT_SCREEN("Insert coin", "or BT login");
    open_admin();
    ASSERT_ADMIN_MENU();
}

static void beam_pattern_is_ignored_while_a_customer_uses_the_machine(void)
{
    insert_coin();
    open_admin();
    ASSERT_SCREEN("Cash $10", "Select item");
    login();
    wait_notice();
    open_admin();
    ASSERT_SCREEN("Account $10", "Select item");
}

static void beam_block_begun_outside_idle_does_not_count(void)
{
    login();
    wait_notice();
    logout();
    ASSERT_SCREEN("Logged out", "");
    run_ms(NOTICE_SHOW_MS - 500);
    open_admin();                       /* 第一下在訊息消失前 0.5 秒就開始 */
    ASSERT_SCREEN("Insert coin", "or BT login");
    open_admin();
    ASSERT_ADMIN_MENU();
}

static void pattern_started_before_a_coin_does_not_continue_after_it(void)
{
    block_beam(1200);
    run_ms(100);
    block_beam(1200);
    insert_coin();
    buy(3);                             /* 額度用完，出貨後回到待機 */
    finish_dispensing();
    wait_thanks();
    block_beam(200);
    run_ms(500);
    ASSERT_SCREEN("Insert coin", "or BT login");
}

static void admin_exit_button_keeps_credit(void)
{
    insert_coin();
    run_ms(IDLE_TIMEOUT_MS);
    open_admin();
    ASSERT_ADMIN_MENU();
    press(4);
    ASSERT_SCREEN("Admin mode", "Bye");
    wait_notice();
    ASSERT_SCREEN("Insert coin", "Credit $10");
}

static void admin_menu_closes_after_60_s(void)
{
    open_admin();
    press(OK_BUTTON);                   /* 確認鍵沒有功能，但算有人在操作 */
    ASSERT_ADMIN_MENU();
    run_ms(ADMIN_TIMEOUT_MS - 1);
    ASSERT_ADMIN_MENU();
    run_ms(1);
    ASSERT_SCREEN("Insert coin", "or BT login");
}

/* ---- 管理者模式：客人投幣或登入 ---- */

static void coin_in_the_admin_menu_becomes_credit(void)
{
    open_admin();
    insert_coin();
    ASSERT_ADMIN_MENU();
    press(4);
    wait_notice();
    ASSERT_SCREEN("Insert coin", "Credit $10");
}

static void coin_restarts_the_admin_idle_time(void)
{
    open_admin();
    run_ms(ADMIN_TIMEOUT_MS / 2);
    insert_coin();
    run_ms(ADMIN_TIMEOUT_MS - 1);
    ASSERT_ADMIN_MENU();
    run_ms(1);
    ASSERT_SCREEN("Insert coin", "Credit $10");
}

static void login_in_the_admin_menu_opens_the_account(void)
{
    open_admin();
    insert_coin();
    login();
    ASSERT_SCREEN("Login OK", "Saved $10");
    TEST_ASSERT_EQUAL(10, balance);
    wait_notice();
    ASSERT_SCREEN("Account $10", "Select item");
}

static void credit_that_does_not_fit_stays_from_admin(void)
{
    balance = ACC_BAL_MAX - 9;
    open_admin();
    insert_coin();
    login();
    ASSERT_SCREEN("Login OK", "Account full");
    TEST_ASSERT_EQUAL(ACC_BAL_MAX - 9, balance);
    logout();
    wait_notice();
    ASSERT_SCREEN("Insert coin", "Credit $10");
}

static void login_already_gone_keeps_the_admin_menu(void)
{
    open_admin();
    insert_coin();
    phone_logs_in();
    phone_logs_out();
    run_ms(1);
    ASSERT_ADMIN_MENU();
    press(4);
    wait_notice();
    ASSERT_SCREEN("Insert coin", "Credit $10");
}

/* ---- 管理者模式：銷量、補貨、帳號數 ---- */

/* 投足夠的錢，用現金買一個商品，出貨完回到主畫面 */
static void sell(unsigned char item)
{
    insert_coin();
    if (item <= 2) insert_coin();
    buy(item);
    finish_dispensing();
    wait_thanks();
}

/* 查詢結果顯示 3 秒後回到選單 */
static void assert_returns_to_menu_after_3_s(void)
{
    char shown[17];
    snprintf(shown, sizeof shown, "%s", line1);
    run_ms(ADMIN_SHOW_MS - 1);
    TEST_ASSERT_EQUAL_STRING(shown, line1);
    run_ms(1);
    ASSERT_ADMIN_MENU();
}

static void admin_shows_sales_from_cash_account_and_phone(void)
{
    sell(1);
    sell(1);
    open_admin();
    press(1);
    ASSERT_SCREEN("Sold 1:2 2:0", "     3:0 4:0");
    assert_returns_to_menu_after_3_s();

    login();
    wait_notice();
    balance = 20;
    buy(3);
    finish_dispensing();
    wait_thanks();
    phone_buy(4, PRICE_ITEM4);
    run_ms(1);
    finish_dispensing();
    wait_thanks();
    logout();
    wait_notice();
    open_admin();
    press(1);
    ASSERT_SCREEN("Sold 1:2 2:0", "     3:1 4:1");
}

static void refunded_purchase_is_not_a_sale(void)
{
    unsigned char i;
    for (i = 0; i < 3; i++) sell(1);
    login();
    wait_notice();
    balance = 20;
    phone_buy(1, PRICE_ITEM1);
    run_ms(1);
    ASSERT_SCREEN("Sold out", "Refunded");
    wait_error();
    logout();
    wait_notice();
    open_admin();
    press(1);
    ASSERT_SCREEN("Sold 1:3 2:0", "     3:0 4:0");
}

static void restocking_fills_every_slot_and_keeps_the_rest(void)
{
    unsigned char i;
    for (i = 0; i < 3; i++) sell(1);
    sell(3);
    insert_coin();
    run_ms(IDLE_TIMEOUT_MS);
    open_admin();
    press(2);
    ASSERT_SCREEN("Restocked", "Stock 3/3/5/5");
    assert_returns_to_menu_after_3_s();
    press(1);
    ASSERT_SCREEN("Sold 1:3 2:0", "     3:1 4:0");
    run_ms(ADMIN_SHOW_MS);
    press(4);
    wait_notice();
    ASSERT_SCREEN("Insert coin", "Credit $10");

    for (i = 0; i < 3; i++) sell(1);
    insert_coin();
    buy(1);
    ASSERT_SCREEN("Item 1 sold out", "Choose another");
    wait_error();
    for (i = 0; i < 5; i++) sell(3);
    buy(3);
    ASSERT_SCREEN("Item 3 sold out", "Choose another");
}

static void sold_count_stops_at_999(void)
{
    unsigned int i;
    for (i = 0; i < 1001; i++) {
        if (i % 5 == 0) {
            open_admin();
            press(2);
            run_ms(ADMIN_SHOW_MS);
            press(4);
            wait_notice();
        }
        sell(3);
        if (i == 998 || i == 1000) {
            open_admin();
            press(1);
            ASSERT_SCREEN("Sold 1:0 2:0", "     3:999 4:0");
            run_ms(ADMIN_SHOW_MS);
            press(4);
            wait_notice();
        }
    }
}

static void admin_shows_the_number_of_accounts(void)
{
    accounts = 3;
    open_admin();
    press(3);
    ASSERT_SCREEN("Accounts", "3 / 8");
    assert_returns_to_menu_after_3_s();
}

/* ---- 反應力小遊戲 ---- */

#define BEAM_DEBOUNCE_MS  20
#define GO_TEXT           "      GO!"
#define ASSERT_GAME_STARTED()  ASSERT_SCREEN("Bonus game!", "Block beam on GO")

/* 等到 GO! 出現，回傳等了多久 */
static unsigned int wait_for_go(void)
{
    unsigned int ms = 0;
    while (strcmp(line1, GO_TEXT) != 0 && ms <= GAME_WAIT_MAX_MS) {
        run_ms(1);
        ms++;
    }
    TEST_ASSERT_EQUAL_STRING(GO_TEXT, line1);
    return ms;
}

/* GO! 剛出現時呼叫：讓機器在 ms 毫秒後確認光束被擋（包含 20 ms 防彈跳），再放開 */
static void react_after(unsigned int ms)
{
    run_ms(ms - BEAM_DEBOUNCE_MS - 1);
    PORTBbits.RB1 = 0;
    run_ms(BEAM_DEBOUNCE_MS + 1);
    PORTBbits.RB1 = 1;
}

/* 現金買商品 3，返回時遊戲剛開始，機器上剩 left 元 */
static void buy_until_game(unsigned int left)
{
    unsigned int paid;
    for (paid = 0; paid < left + PRICE_ITEM3; paid += 10) insert_coin();
    buy(3);
    finish_dispensing();
    wait_notice();
}

static void game_starts_after_a_cash_purchase(void)
{
    buy_until_game(0);
    ASSERT_GAME_STARTED();
    (void)wait_for_go();
    ASSERT_SCREEN(GO_TEXT, "");
}

static void game_starts_after_account_and_phone_purchases(void)
{
    balance = 20;
    login();
    wait_notice();
    buy(3);
    finish_dispensing();
    wait_notice();
    ASSERT_GAME_STARTED();
    phone_buy(3, PRICE_ITEM3);
    finish_dispensing();
    wait_notice();
    ASSERT_GAME_STARTED();
}

static void go_appears_after_a_varying_wait(void)
{
    unsigned int i, ms, shortest = 60000, longest = 0;
    for (i = 0; i < 8; i++) {
        setUp();
        run_ms(i * 300);
        buy_until_game(0);
        ms = wait_for_go();
        TEST_ASSERT_TRUE(ms >= 1500 && ms <= 3500);
        if (ms < shortest) shortest = ms;
        if (ms > longest) longest = ms;
    }
    TEST_ASSERT_TRUE(longest - shortest > 1000);
}

static void blocking_before_go_is_too_early(void)
{
    buy_until_game(0);
    run_ms(1000);
    PORTBbits.RB1 = 0;
    run_ms(BEAM_DEBOUNCE_MS + 1);
    ASSERT_SCREEN("Too early!", "Wait for GO");
    PORTBbits.RB1 = 1;
    run_ms(GAME_RESULT_MS - 1);
    ASSERT_SCREEN("Too early!", "Wait for GO");
    run_ms(1);
    ASSERT_SCREEN("Insert coin", "or BT login");
}

static void hand_already_in_the_beam_is_too_early(void)
{
    insert_coin();
    buy(3);
    PORTBbits.RB1 = 0;
    finish_dispensing();
    wait_notice();
    run_ms(1);
    ASSERT_SCREEN("Too early!", "Wait for GO");
}

static void no_reaction_is_too_slow(void)
{
    buy_until_game(10);
    (void)wait_for_go();
    run_ms(GAME_GO_MS - 1);
    ASSERT_SCREEN(GO_TEXT, "");
    run_ms(1);
    ASSERT_SCREEN("Too slow!", "");
    run_ms(GAME_RESULT_MS);
    ASSERT_SCREEN("Cash $10", "Select item");
}

static void slowest_valid_reaction_is_the_first_record(void)
{
    buy_until_game(0);
    (void)wait_for_go();
    react_after(GAME_GO_MS - 1);
    ASSERT_SCREEN("Congratulations!", "New Record 1.99s");
}

static void reaction_at_the_limit_is_too_slow(void)
{
    buy_until_game(0);
    (void)wait_for_go();
    react_after(GAME_GO_MS);
    ASSERT_SCREEN("Too slow!", "");
}

/* 用 ms 毫秒玩一次，結果訊息（和獎品）結束後回到主畫面 */
static void play(unsigned int ms)
{
    buy_until_game(0);
    (void)wait_for_go();
    react_after(ms);
}

#define PRIZE_SHOW_MS  (PRIZE_BLINK_MS * (PRIZE_BLINKS - 1) + RECORD_HOLD_MS)

static void end_game(void)
{
    run_ms(PRIZE_SHOW_MS + PRIZE_HOLD_MS + DISPENSE_MS + NOTICE_SHOW_MS + GAME_RESULT_MS);
}

static void slower_reaction_shows_the_best_time(void)
{
    play(300);
    ASSERT_SCREEN("Congratulations!", "New Record 0.30s");
    end_game();
    play(420);
    ASSERT_SCREEN("Time 0.42s", "Best 0.30s");
    TEST_ASSERT_EQUAL_HEX8(0, busy_slots());
    end_game();
    play(300);                          /* 一樣快不算破紀錄 */
    ASSERT_SCREEN("Time 0.30s", "Best 0.30s");
}

static void selecting_an_item_ends_the_game(void)
{
    buy_until_game(10);
    press(3);
    ASSERT_SCREEN("Item 3  $10", "Press OK");
    block_beam(100);
    run_ms(4000);
    ASSERT_SCREEN("Item 3  $10", "Press OK");
}

static void coin_ends_the_game(void)
{
    buy_until_game(0);
    (void)wait_for_go();
    insert_coin();
    ASSERT_SCREEN("Cash $10", "Select item");
    block_beam(100);
    ASSERT_SCREEN("Cash $10", "Select item");
}

static void login_ends_the_game(void)
{
    buy_until_game(10);
    login();
    ASSERT_SCREEN("Login OK", "Saved $10");
    wait_notice();
    ASSERT_SCREEN("Account $10", "Select item");
}

static void logout_ends_the_game(void)
{
    balance = 20;
    login();
    wait_notice();
    buy(3);
    finish_dispensing();
    wait_notice();
    ASSERT_GAME_STARTED();
    logout();
    ASSERT_SCREEN("Logged out", "");
    wait_notice();
    ASSERT_SCREEN("Insert coin", "or BT login");
}

static void coin_during_thank_you_from_idle_cancels_the_game(void)
{
    insert_coin();
    buy(3);
    finish_dispensing();
    coin_edge();
    run_ms(1);
    ASSERT_SCREEN("Cash $10", "Select item");
    run_ms(NOTICE_SHOW_MS + 100);
    ASSERT_SCREEN("Cash $10", "Select item");
}

static void coin_during_thank_you_with_credit_keeps_the_game(void)
{
    insert_coin();
    insert_coin();
    buy(3);
    finish_dispensing();
    coin_edge();
    wait_notice();
    ASSERT_GAME_STARTED();
    press(3);
    press(OK_BUTTON);
    finish_dispensing();
    wait_thanks();
    ASSERT_SCREEN("Cash $10", "Select item");
}

static void another_login_during_thank_you_cancels_the_game(void)
{
    balance = 20;
    login();
    wait_notice();
    buy(3);
    finish_dispensing();
    phone_logs_in();
    balance_pending = 1;
    wait_notice();
    ASSERT_SCREEN("Account $10", "Select item");
}

static void refund_during_thank_you_cancels_the_game(void)
{
    unsigned char i;
    balance = 100;
    login();
    wait_notice();
    for (i = 0; i < 4; i++) {
        phone_buy(3, PRICE_ITEM3);
        finish_dispensing();
        wait_thanks();
    }
    phone_buy(3, PRICE_ITEM3);
    finish_dispensing();
    phone_buy(3, PRICE_ITEM3);
    ASSERT_SCREEN("Sold out", "Refunded");
    wait_error();
    ASSERT_SCREEN("Account $50", "Select item");
}

static void admin_pattern_does_not_count_during_the_game(void)
{
    buy_until_game(0);
    block_beam(1200);                   /* 太早，遊戲結束 */
    run_ms(GAME_RESULT_MS);
    ASSERT_SCREEN("Insert coin", "or BT login");
    block_beam(1200);
    run_ms(500);
    block_beam(200);
    run_ms(500);
    ASSERT_SCREEN("Insert coin", "or BT login");
    open_admin();
    ASSERT_ADMIN_MENU();
}

/* ---- 小遊戲的獎品 ---- */


/* 新紀錄閃完、獎品畫面停完，返回時第 4 道剛開始出貨 */
static void wait_prize(void)
{
    run_ms(PRIZE_SHOW_MS + PRIZE_HOLD_MS);
    TEST_ASSERT_EQUAL_HEX8(1u << 3, busy_slots());
}

static void prize_text_blinks_before_dispensing(void)
{
    unsigned char i;
    buy_until_game(0);
    (void)wait_for_go();
    react_after(300);
    for (i = 0; i < PRIZE_BLINKS; i++) {
        ASSERT_SCREEN(i % 2 == 0 ? "Congratulations!" : "", i % 2 == 0 ? "New Record 0.30s" : "");
        run_ms((i == PRIZE_BLINKS - 1 ? RECORD_HOLD_MS : PRIZE_BLINK_MS) - 1);
        ASSERT_SCREEN(i % 2 == 0 ? "Congratulations!" : "", i % 2 == 0 ? "New Record 0.30s" : "");
        TEST_ASSERT_EQUAL_HEX8(0, busy_slots());
        TEST_ASSERT_EQUAL(1, machine_is_busy());    /* 手機購買回 BUSY */
        run_ms(1);
    }
    ASSERT_SCREEN("Enjoy Item #4", "for Free!");
    run_ms(PRIZE_HOLD_MS - 1);
    ASSERT_SCREEN("Enjoy Item #4", "for Free!");
    TEST_ASSERT_EQUAL_HEX8(0, busy_slots());
    TEST_ASSERT_EQUAL(1, machine_is_busy());
    run_ms(1);
    TEST_ASSERT_EQUAL_HEX8(1u << 3, busy_slots());
    run_ms(DISPENSE_MS - 1);
    ASSERT_SCREEN("Enjoy Item #4", "for Free!");
    run_ms(1);
    ASSERT_SCREEN("Thank you!", "Take your item");
}

static void buttons_and_coins_wait_while_the_prize_text_blinks(void)
{
    buy_until_game(10);
    (void)wait_for_go();
    react_after(300);
    press(3);
    press(OK_BUTTON);
    insert_coin();
    run_ms(PRIZE_SHOW_MS + PRIZE_HOLD_MS);
    TEST_ASSERT_EQUAL_HEX8(1u << 3, busy_slots());
    finish_dispensing();
    wait_notice();
    ASSERT_SCREEN("Cash $20", "Select item");
}

static void record_wins_a_free_item_from_slot_4(void)
{
    buy_until_game(10);
    (void)wait_for_go();
    react_after(300);
    ASSERT_SCREEN("Congratulations!", "New Record 0.30s");
    wait_prize();
    TEST_ASSERT_EQUAL(1, machine_is_busy());
    finish_dispensing();
    ASSERT_SCREEN("Thank you!", "Take your item");
    TEST_ASSERT_EQUAL(0, machine_is_busy());
    wait_notice();
    ASSERT_SCREEN("Cash $10", "Select item");       /* 沒扣錢，也沒有第二次遊戲 */
}

static void prize_from_idle_returns_to_idle(void)
{
    play(300);
    wait_prize();
    finish_dispensing();
    wait_notice();
    ASSERT_SCREEN("Insert coin", "or BT login");
}

static void prize_in_account_mode_takes_no_money(void)
{
    balance = 30;
    login();
    wait_notice();
    buy(3);
    finish_dispensing();
    wait_notice();
    (void)wait_for_go();
    react_after(300);
    wait_prize();
    finish_dispensing();
    wait_notice();
    TEST_ASSERT_EQUAL(20, balance);
    ASSERT_SCREEN("Account $20", "Select item");
}

static void only_a_faster_reaction_wins_again(void)
{
    play(300);
    end_game();
    play(300);
    TEST_ASSERT_EQUAL_HEX8(0, busy_slots());
    end_game();
    play(299);
    ASSERT_SCREEN("Congratulations!", "New Record 0.29s");
    wait_prize();
}

static void game_after_the_next_purchase_follows_a_prize(void)
{
    play(300);
    end_game();
    buy_until_game(0);
    ASSERT_GAME_STARTED();
}

static void prize_lowers_the_stock_but_is_not_a_sale(void)
{
    unsigned char i;
    play(300);
    end_game();
    open_admin();
    press(1);
    ASSERT_SCREEN("Sold 1:0 2:0", "     3:1 4:0");
    run_ms(ADMIN_SHOW_MS);
    press(4);
    wait_notice();
    for (i = 0; i < 4; i++) sell(4);    /* 原本 5 個，送掉 1 個 */
    insert_coin();
    buy(4);
    ASSERT_SCREEN("Item 4 sold out", "Choose another");
}

static void record_without_stock_is_kept_but_wins_nothing(void)
{
    unsigned char i;
    for (i = 0; i < 5; i++) sell(4);
    play(300);
    ASSERT_SCREEN("Congratulations!", "New Record 0.30s");
    run_ms(PRIZE_BLINK_MS);
    ASSERT_SCREEN("", "");
    run_ms(PRIZE_SHOW_MS - PRIZE_BLINK_MS - 1);
    ASSERT_SCREEN("Congratulations!", "New Record 0.30s");
    TEST_ASSERT_EQUAL_HEX8(0, busy_slots());
    TEST_ASSERT_EQUAL(0, machine_is_busy());
    run_ms(1);
    ASSERT_SCREEN("Insert coin", "or BT login");
    play(420);
    ASSERT_SCREEN("Time 0.42s", "Best 0.30s");
}

static void login_stops_the_blinking_without_a_prize(void)
{
    unsigned char i;
    for (i = 0; i < 5; i++) sell(4);
    play(300);
    login();
    for (i = 0; i < 10; i++) {
        ASSERT_SCREEN("Login OK", "");
        run_ms(100);
    }
}

static void phone_purchase_comes_before_a_prize(void)
{
    balance = 30;
    login();
    wait_notice();
    buy(3);
    finish_dispensing();
    wait_notice();
    (void)wait_for_go();
    run_ms(300);
    PORTBbits.RB1 = 0;
    run_ms(BEAM_DEBOUNCE_MS);           /* 下一圈就會確認光束被擋 */
    phone_buy(1, PRICE_ITEM1);
    TEST_ASSERT_EQUAL_HEX8(1u << 0, busy_slots());
    TEST_ASSERT_EQUAL(0, balance);
    PORTBbits.RB1 = 1;
    finish_dispensing();
    wait_notice();
    ASSERT_GAME_STARTED();              /* 付錢買的，所以有新的遊戲 */
}

static void coin_comes_before_a_prize(void)
{
    buy_until_game(10);
    run_ms(LOCKOUT_MS);
    (void)wait_for_go();
    run_ms(300);
    PORTBbits.RB1 = 0;
    run_ms(BEAM_DEBOUNCE_MS);
    coin_edge();
    run_ms(1);
    ASSERT_SCREEN("Cash $20", "Select item");
    TEST_ASSERT_EQUAL_HEX8(0, busy_slots());
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(power_on_asks_for_coin_or_login);
    RUN_TEST(each_coin_adds_10);
    RUN_TEST(selecting_shows_item_and_price);
    RUN_TEST(last_selection_before_ok_is_bought);
    RUN_TEST(holding_ok_while_tapping_an_item_does_not_buy);
    RUN_TEST(ok_works_while_an_item_button_is_held);
    RUN_TEST(each_item_takes_its_price_and_runs_only_its_slot);
    RUN_TEST(remaining_credit_can_buy_again);
    RUN_TEST(spending_all_credit_returns_to_idle);
    RUN_TEST(not_enough_money_is_refused);
    RUN_TEST(sold_out_item_is_refused);
    RUN_TEST(each_slot_starts_with_its_own_stock);
    RUN_TEST(ok_without_selection_does_nothing);
    RUN_TEST(buttons_are_ignored_while_a_message_shows);
    RUN_TEST(tick_during_the_pass_keeps_the_selection);
    RUN_TEST(selection_clears_after_timeout);
    RUN_TEST(selecting_again_restarts_the_selection_time);
    RUN_TEST(idle_cash_returns_to_idle_and_keeps_credit);
    RUN_TEST(coin_restarts_the_idle_time);
    RUN_TEST(button_restarts_the_idle_time);
    RUN_TEST(button_resumes_with_kept_credit_without_selecting);
    RUN_TEST(coin_adds_to_kept_credit);
    RUN_TEST(button_without_credit_stays_idle);
    RUN_TEST(messages_disappear_after_their_time);
    RUN_TEST(coin_during_a_message_counts_without_hiding_it);
    RUN_TEST(login_shows_account_balance);
    RUN_TEST(login_from_cash_moves_credit_into_account);
    RUN_TEST(login_from_idle_moves_kept_credit_into_account);
    RUN_TEST(coins_go_to_the_account_when_logged_in);
    RUN_TEST(purchase_takes_money_from_the_account);
    RUN_TEST(account_without_enough_money_is_refused);
    RUN_TEST(logout_returns_to_idle);
    RUN_TEST(idle_account_is_logged_out);
    RUN_TEST(coin_restarts_the_account_idle_time);
    RUN_TEST(button_restarts_the_account_idle_time);
    RUN_TEST(account_selection_clears_after_timeout);
    RUN_TEST(logout_before_login_is_discarded);
    RUN_TEST(repeated_login_does_not_log_in_again_after_logout);
    RUN_TEST(phone_purchase_is_dispensed_without_paying_again);
    RUN_TEST(sold_out_phone_purchase_is_refunded);
    RUN_TEST(phone_purchase_restarts_the_idle_time);
    RUN_TEST(balance_change_redraws_and_restarts_the_idle_time);
    RUN_TEST(phone_commands_are_read_while_dispensing);
    RUN_TEST(purchases_during_start_up_take_no_money);
    RUN_TEST(busy_only_while_dispensing);
    RUN_TEST(buttons_while_dispensing_do_not_buy_again);
    RUN_TEST(only_first_coin_counts_while_dispensing);
    RUN_TEST(login_waits_until_dispensing_ends);
    RUN_TEST(logout_waits_until_dispensing_ends);
    RUN_TEST(coin_and_login_during_a_cash_purchase);
    RUN_TEST(coin_and_logout_together);
    RUN_TEST(coin_and_phone_purchase_together);
    RUN_TEST(credit_that_does_not_fit_stays_from_cash);
    RUN_TEST(credit_that_does_not_fit_stays_from_idle);
    RUN_TEST(coin_that_does_not_fit_stays);
    RUN_TEST(refund_that_does_not_fit_stays);
    RUN_TEST(new_login_clears_the_selection);
    RUN_TEST(login_and_disconnect_during_a_cash_purchase);
    RUN_TEST(reconnecting_during_an_account_purchase);
    RUN_TEST(beam_pattern_opens_the_admin_menu);
    RUN_TEST(beam_pattern_limits);
    RUN_TEST(beam_gap_just_under_2_s_is_accepted);
    RUN_TEST(long_beam_gap_restarts_the_pattern);
    RUN_TEST(beam_pattern_is_ignored_while_a_customer_uses_the_machine);
    RUN_TEST(beam_block_begun_outside_idle_does_not_count);
    RUN_TEST(pattern_started_before_a_coin_does_not_continue_after_it);
    RUN_TEST(admin_exit_button_keeps_credit);
    RUN_TEST(admin_menu_closes_after_60_s);
    RUN_TEST(coin_in_the_admin_menu_becomes_credit);
    RUN_TEST(coin_restarts_the_admin_idle_time);
    RUN_TEST(login_in_the_admin_menu_opens_the_account);
    RUN_TEST(credit_that_does_not_fit_stays_from_admin);
    RUN_TEST(login_already_gone_keeps_the_admin_menu);
    RUN_TEST(admin_shows_sales_from_cash_account_and_phone);
    RUN_TEST(refunded_purchase_is_not_a_sale);
    RUN_TEST(restocking_fills_every_slot_and_keeps_the_rest);
    RUN_TEST(sold_count_stops_at_999);
    RUN_TEST(admin_shows_the_number_of_accounts);
    RUN_TEST(game_starts_after_a_cash_purchase);
    RUN_TEST(game_starts_after_account_and_phone_purchases);
    RUN_TEST(go_appears_after_a_varying_wait);
    RUN_TEST(blocking_before_go_is_too_early);
    RUN_TEST(hand_already_in_the_beam_is_too_early);
    RUN_TEST(no_reaction_is_too_slow);
    RUN_TEST(slowest_valid_reaction_is_the_first_record);
    RUN_TEST(reaction_at_the_limit_is_too_slow);
    RUN_TEST(slower_reaction_shows_the_best_time);
    RUN_TEST(selecting_an_item_ends_the_game);
    RUN_TEST(coin_ends_the_game);
    RUN_TEST(login_ends_the_game);
    RUN_TEST(logout_ends_the_game);
    RUN_TEST(coin_during_thank_you_from_idle_cancels_the_game);
    RUN_TEST(coin_during_thank_you_with_credit_keeps_the_game);
    RUN_TEST(another_login_during_thank_you_cancels_the_game);
    RUN_TEST(refund_during_thank_you_cancels_the_game);
    RUN_TEST(admin_pattern_does_not_count_during_the_game);
    RUN_TEST(prize_text_blinks_before_dispensing);
    RUN_TEST(buttons_and_coins_wait_while_the_prize_text_blinks);
    RUN_TEST(record_wins_a_free_item_from_slot_4);
    RUN_TEST(prize_from_idle_returns_to_idle);
    RUN_TEST(prize_in_account_mode_takes_no_money);
    RUN_TEST(only_a_faster_reaction_wins_again);
    RUN_TEST(game_after_the_next_purchase_follows_a_prize);
    RUN_TEST(prize_lowers_the_stock_but_is_not_a_sale);
    RUN_TEST(record_without_stock_is_kept_but_wins_nothing);
    RUN_TEST(login_stops_the_blinking_without_a_prize);
    RUN_TEST(phone_purchase_comes_before_a_prize);
    RUN_TEST(coin_comes_before_a_prize);
    return UNITY_END();
}
