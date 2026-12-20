/*
 * account.h - 使用者帳戶（名稱、PIN、餘額），存在資料 EEPROM 0x20~0xAF
 *
 * 斷電後帳戶和餘額都還在。同一時間只有一個人登入，登入中的帳戶資料另外放在 RAM。
 * 商品價格也定義在這裡，machine.c（現金、帳戶購買）和 bt.c（BUY 指令）共用。
 * 只能在主迴圈呼叫：註冊和改餘額會寫 EEPROM，每個改變的位元組約 4 ms。
 */
#ifndef ACCOUNT_H
#define ACCOUNT_H

#define ITEM_COUNT      4       /* 商品數 */
#define PRICE_ITEM1     20u     /* 各商品價格（元） */
#define PRICE_ITEM2     20u
#define PRICE_ITEM3     10u
#define PRICE_ITEM4     10u

#define ACC_MAX_ACCOUNTS    8
#define ACC_NAME_LEN        8       /* 1~8 個 A-Z、0-9 */
#define ACC_PIN_LEN         4       /* 剛好 4 位數字 */
#define ACC_BAL_MAX         9999u   /* 餘額上限 */

/* account_register() 的回傳值 */
#define ACC_REG_OK          0
#define ACC_REG_BAD_FORMAT  1
#define ACC_REG_NAME_TAKEN  2
#define ACC_REG_FULL        3

/* EEPROM 是空的或還是舊格式時，清除所有帳戶；由 bt_init() 呼叫 */
void account_init(void);

/* 建立餘額 0 的新帳戶並直接登入，回傳 ACC_REG_*；沒有刪除帳戶的功能 */
unsigned char account_register(const char *name, const char *pin);
/* 目前有幾個帳戶 */
unsigned char account_count(void);

/* 1 = 登入成功（取代目前登入的人）；0 = 名稱或 PIN 錯誤，登入狀態不變 */
unsigned char account_login(const char *name, const char *pin);
/* 登出 */
void account_logout(void);
/* 目前有沒有人登入 */
unsigned char account_is_logged_in(void);
const char *account_name(void);         /* 登入者名稱；沒登入時回傳 "" */

unsigned int account_balance(void);     /* 登入者餘額；沒登入時回傳 0 */
/* 存錢。1 = 成功；0 = 沒登入、金額為 0，或會超過 ACC_BAL_MAX */
unsigned char account_add(unsigned int amount);
/* 扣錢。1 = 成功；0 = 沒登入或餘額不足 */
unsigned char account_deduct(unsigned int amount);

unsigned int account_item_price(unsigned char item);   /* 商品 1~ITEM_COUNT 的價格，其他回傳 0 */
/* 扣掉該商品的價格。1 = 成功；0 = 商品編號錯誤、沒登入或餘額不足 */
unsigned char account_buy(unsigned char item);

#endif
