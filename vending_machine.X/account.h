/* account.h - EEPROM 帳戶，使用 0x20..0xFF（負責：林勁博） */
#ifndef ACCOUNT_H
#define ACCOUNT_H

/* 目前登入帳戶的餘額 */
unsigned int account_balance(void);
/* 儲值 */
void     account_add(unsigned int amount);
/* 扣款：成功回傳 1，餘額不足回傳 0（不扣） */
unsigned char  account_deduct(unsigned int amount);
/* 登出 */
void     account_logout(void);

#endif
