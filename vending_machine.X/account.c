/*
 * account.c - 帳戶（負責：林勁博）
 * 目前為暫代版本：餘額放 RAM。
 * TODO(林勁博)：改用 EEPROM 0x20..0xFF、登入時名稱不存在自動建立。
 */
#include "config.h"
#include "account.h"

static unsigned int balance = 0;

unsigned int account_balance(void)
{
    return balance;
}

void account_add(unsigned int amount)
{
    balance += amount;
}

unsigned char account_deduct(unsigned int amount)
{
    if (balance < amount) return 0;
    balance -= amount;
    return 1;
}

void account_logout(void)
{
}
