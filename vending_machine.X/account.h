/*
 * account.h - 帳戶：帳號、PIN、餘額存在 PIC 內建 EEPROM，斷電不會掉（負責：林勁博）
 *
 * 使用 EEPROM 0x20..0xFF（0x00..0x1F 留給別人）。
 * 主程式跟 bt.c 都可以呼叫；全部都在主迴圈呼叫，不可以在 ISR 裡叫
 * （改餘額會寫 EEPROM，一個 byte 約 4 ms）。
 *
 * 一般流程：
 *   account_init();                      開機一次（bt_init() 裡面已經呼叫了）
 *   account_login("COEN", "1234");       藍牙 LOGIN 會自動呼叫
 *   if (account_buy(1)) { 出貨 }         按實體按鈕買 1 號商品
 *   account_add(10);                     投幣儲值
 *   account_logout();
 */
#ifndef ACCOUNT_H
#define ACCOUNT_H

/* ---- 商品價格：Coen 要改就改這裡 ---- */
#define ITEM_COUNT      4
#define PRICE_ITEM1     10u
#define PRICE_ITEM2     10u
#define PRICE_ITEM3     20u
#define PRICE_ITEM4     20u

/* ---- 帳戶限制 ---- */
#define ACC_COUNT       3       /* 內建帳戶數，預設帳戶寫在 account.c 的 def_xxx[] */
#define ACC_NAME_LEN    8       /* 名字最多 8 個字 */
#define ACC_PIN_LEN     4       /* PIN 固定 4 位數 */
#define ACC_BAL_MAX     9999u   /* 餘額上限，LCD 顯示得下 */

/* 開機呼叫一次：EEPROM 是空的（剛燒錄完）就寫入預設帳戶 COEN/1234 $100 等 */
void account_init(void);

/* 登入：帳號跟 PIN 都對回傳 1；錯回傳 0，原本的登入狀態不變。
 * 已經登入別人時，登入成功就直接換成新帳號 */
unsigned char account_login(const char *name, const char *pin);
/* 登出 */
void account_logout(void);
/* 有人登入回傳 1 */
unsigned char account_is_logged_in(void);
/* 目前登入的帳號名字，沒登入回傳 "" */
const char *account_name(void);

/* 目前登入帳戶的餘額，沒登入回傳 0 */
unsigned int account_balance(void);
/* 儲值：成功回傳 1；沒登入、金額 0、或超過 ACC_BAL_MAX 回傳 0（不加） */
unsigned char account_add(unsigned int amount);
/* 扣款：成功回傳 1；沒登入或餘額不足回傳 0（不扣） */
unsigned char account_deduct(unsigned int amount);

/* 商品 1..ITEM_COUNT 的價格，編號錯回傳 0 */
unsigned int account_item_price(unsigned char item);
/* 買商品 item（1..ITEM_COUNT）：扣掉它的價格，成功回傳 1；編號錯、沒登入、錢不夠回傳 0 */
unsigned char account_buy(unsigned char item);

#endif
