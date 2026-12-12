/*
 * test_account.c - EEPROM 帳戶：註冊、登入、餘額、斷電後保留
 *
 * 每個測試都從空白的 EEPROM 開始。
 */
#include <stdio.h>
#include <string.h>
#include <xc.h>
#include "unity.h"
#include "account.h"

#define NAME    "COEN"
#define PIN     "1234"

void setUp(void)
{
    memset(fake_eeprom, 0xFF, sizeof fake_eeprom);
    account_init();
}

void tearDown(void) {}

/* 註冊並登入 NAME，餘額 money */
static void register_with(unsigned int money)
{
    TEST_ASSERT_EQUAL(ACC_REG_OK, account_register(NAME, PIN));
    if (money > 0) TEST_ASSERT_EQUAL(1, account_add(money));
}

static void assert_logged_out(void)
{
    TEST_ASSERT_EQUAL(0, account_is_logged_in());
    TEST_ASSERT_EQUAL_STRING("", account_name());
    TEST_ASSERT_EQUAL(0, account_balance());
}

/* ---- 註冊 ---- */

static void blank_eeprom_has_no_accounts(void)
{
    assert_logged_out();
    TEST_ASSERT_EQUAL(0, account_count());
    TEST_ASSERT_EQUAL(0, account_login(NAME, PIN));
    TEST_ASSERT_EQUAL(0, account_login("", ""));
}

static void register_creates_empty_account_and_logs_in(void)
{
    register_with(0);
    TEST_ASSERT_EQUAL(1, account_is_logged_in());
    TEST_ASSERT_EQUAL_STRING(NAME, account_name());
    TEST_ASSERT_EQUAL(0, account_balance());
    TEST_ASSERT_EQUAL(1, account_count());
}

static void register_refuses_bad_name_or_pin(void)
{
    TEST_ASSERT_EQUAL(ACC_REG_BAD_FORMAT, account_register("", PIN));
    TEST_ASSERT_EQUAL(ACC_REG_BAD_FORMAT, account_register("ABCDEFGHI", PIN));
    TEST_ASSERT_EQUAL(ACC_REG_BAD_FORMAT, account_register("A B", PIN));
    TEST_ASSERT_EQUAL(ACC_REG_BAD_FORMAT, account_register(NAME, "123"));
    TEST_ASSERT_EQUAL(ACC_REG_BAD_FORMAT, account_register(NAME, "12345"));
    TEST_ASSERT_EQUAL(ACC_REG_BAD_FORMAT, account_register(NAME, "12A4"));
    TEST_ASSERT_EQUAL(0, account_count());
    assert_logged_out();
    TEST_ASSERT_EQUAL(ACC_REG_OK, account_register("ABCDEFG8", PIN));   /* 剛好 8 個字 */
    TEST_ASSERT_EQUAL_STRING("ABCDEFG8", account_name());
}

static void register_refuses_taken_name(void)
{
    register_with(50);
    account_logout();
    TEST_ASSERT_EQUAL(ACC_REG_NAME_TAKEN, account_register(NAME, "9999"));
    assert_logged_out();
    TEST_ASSERT_EQUAL(1, account_login(NAME, PIN));     /* 原本的 PIN 和餘額不變 */
    TEST_ASSERT_EQUAL(50, account_balance());
}

static void register_refuses_when_full(void)
{
    char name[3];
    unsigned char i;
    for (i = 0; i < ACC_MAX_ACCOUNTS; i++) {
        sprintf(name, "U%u", i);
        TEST_ASSERT_EQUAL(ACC_REG_OK, account_register(name, PIN));
        TEST_ASSERT_EQUAL(1, account_add(i + 1));
    }
    TEST_ASSERT_EQUAL(ACC_REG_FULL, account_register(NAME, PIN));
    TEST_ASSERT_EQUAL(ACC_MAX_ACCOUNTS, account_count());
    for (i = 0; i < ACC_MAX_ACCOUNTS; i++) {            /* 帳戶互不影響 */
        sprintf(name, "U%u", i);
        TEST_ASSERT_EQUAL(1, account_login(name, PIN));
        TEST_ASSERT_EQUAL(i + 1, account_balance());
    }
}

/* ---- 登入 ---- */

static void login_refuses_wrong_name_or_pin(void)
{
    register_with(0);
    account_logout();
    TEST_ASSERT_EQUAL(0, account_login("COE", PIN));
    TEST_ASSERT_EQUAL(0, account_login("COENX", PIN));
    TEST_ASSERT_EQUAL(0, account_login(NAME, "0000"));
    TEST_ASSERT_EQUAL(0, account_login(NAME, "123"));
    TEST_ASSERT_EQUAL(0, account_login(NAME, "12345"));
    assert_logged_out();
}

static void failed_login_keeps_current_user(void)
{
    register_with(30);
    TEST_ASSERT_EQUAL(0, account_login("BILL", PIN));
    TEST_ASSERT_EQUAL_STRING(NAME, account_name());
    TEST_ASSERT_EQUAL(30, account_balance());
}

static void logout_hides_the_account(void)
{
    register_with(30);
    account_logout();
    assert_logged_out();
}

/* ---- 餘額 ---- */

static void add_refuses_zero_and_more_than_max(void)
{
    register_with(100);
    TEST_ASSERT_EQUAL(0, account_add(0));
    TEST_ASSERT_EQUAL(0, account_add(ACC_BAL_MAX - 100 + 1));
    TEST_ASSERT_EQUAL(100, account_balance());
    TEST_ASSERT_EQUAL(1, account_add(ACC_BAL_MAX - 100));
    TEST_ASSERT_EQUAL(ACC_BAL_MAX, account_balance());
}

static void deduct_allows_exact_balance_but_not_more(void)
{
    register_with(30);
    TEST_ASSERT_EQUAL(0, account_deduct(31));
    TEST_ASSERT_EQUAL(30, account_balance());
    TEST_ASSERT_EQUAL(1, account_deduct(30));
    TEST_ASSERT_EQUAL(0, account_balance());
}

static void money_needs_a_login(void)
{
    register_with(30);
    account_logout();
    TEST_ASSERT_EQUAL(0, account_add(10));
    TEST_ASSERT_EQUAL(0, account_deduct(0));
    TEST_ASSERT_EQUAL(0, account_buy(1));
    TEST_ASSERT_EQUAL(1, account_login(NAME, PIN));
    TEST_ASSERT_EQUAL(30, account_balance());
}

static void buy_deducts_the_item_price(void)
{
    register_with(100);
    TEST_ASSERT_EQUAL(1, account_buy(1));
    TEST_ASSERT_EQUAL(1, account_buy(ITEM_COUNT));
    TEST_ASSERT_EQUAL(100 - PRICE_ITEM1 - PRICE_ITEM4, account_balance());
    TEST_ASSERT_EQUAL(0, account_buy(0));
    TEST_ASSERT_EQUAL(0, account_buy(ITEM_COUNT + 1));
    TEST_ASSERT_EQUAL(100 - PRICE_ITEM1 - PRICE_ITEM4, account_balance());
}

/* 重新上電後要重新登入，餘額還在；大於 255 才會用到餘額的高位元組 */
static void balance_survives_power_loss(void)
{
    register_with(1000);
    account_deduct(10);
    account_init();
    assert_logged_out();
    TEST_ASSERT_EQUAL(1, account_login(NAME, PIN));
    TEST_ASSERT_EQUAL(990, account_balance());
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(blank_eeprom_has_no_accounts);
    RUN_TEST(register_creates_empty_account_and_logs_in);
    RUN_TEST(register_refuses_bad_name_or_pin);
    RUN_TEST(register_refuses_taken_name);
    RUN_TEST(register_refuses_when_full);
    RUN_TEST(login_refuses_wrong_name_or_pin);
    RUN_TEST(failed_login_keeps_current_user);
    RUN_TEST(logout_hides_the_account);
    RUN_TEST(add_refuses_zero_and_more_than_max);
    RUN_TEST(deduct_allows_exact_balance_but_not_more);
    RUN_TEST(money_needs_a_login);
    RUN_TEST(buy_deducts_the_item_price);
    RUN_TEST(balance_survives_power_loss);
    return UNITY_END();
}
