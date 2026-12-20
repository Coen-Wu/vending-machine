/*
 * account.h - 使用者帳戶（名稱、PIN、餘額），存在資料 EEPROM 0x20..0xAF
 * 只能在主迴圈呼叫：註冊和改餘額都會寫 EEPROM（每個 byte 約 4 ms，會稍微卡住主迴圈）。
 * 商品價格也定義在這裡，main.c 和 bt.c 共用。
 */
#ifndef ACCOUNT_H
#define ACCOUNT_H

/* 商品數量與價格（元） */
#define ITEM_COUNT      4
#define PRICE_ITEM1     20u
#define PRICE_ITEM2     20u
#define PRICE_ITEM3     10u
#define PRICE_ITEM4     10u

#define ACC_MAX_ACCOUNTS    8       /* 最多 8 個帳戶 */
#define ACC_NAME_LEN        8       /* 名稱 1~8 個字，只能 A-Z、0-9 */
#define ACC_PIN_LEN         4       /* PIN 剛好 4 位數字 */
#define ACC_BAL_MAX         9999u   /* 餘額上限 */

/* account_register() 的回傳值 */
#define ACC_REG_OK          0       /* 註冊成功（並已登入） */
#define ACC_REG_BAD_FORMAT  1       /* 名稱或 PIN 格式不對 */
#define ACC_REG_NAME_TAKEN  2       /* 名稱已被用過 */
#define ACC_REG_FULL        3       /* 8 個帳戶都用完了 */

/* EEPROM 是空的或是舊版格式時，清掉所有帳戶。由 bt_init() 呼叫。 */
void account_init(void);

/* 建立餘額 0 的新帳戶並直接登入，回傳 ACC_REG_*。沒有刪除帳戶的功能。 */
unsigned char account_register(const char *name, const char *pin);
/* 目前已註冊的帳戶數（管理者模式顯示用） */
unsigned char account_count(void);

/* 1 = 登入成功（會取代原本登入的帳戶）；0 = 名稱或 PIN 錯誤，狀態不變 */
unsigned char account_login(const char *name, const char *pin);
void account_logout(void);
unsigned char account_is_logged_in(void);
const char *account_name(void);         /* 沒登入時回傳 "" */

unsigned int account_balance(void);     /* 沒登入時回傳 0 */
/* 加值。1 = 成功；0 = 沒登入、金額為 0，或加完會超過 ACC_BAL_MAX */
unsigned char account_add(unsigned int amount);
/* 扣款。1 = 成功；0 = 沒登入或餘額不足 */
unsigned char account_deduct(unsigned int amount);

unsigned int account_item_price(unsigned char item);   /* item 1..ITEM_COUNT，其他回傳 0 */
/* 扣掉商品的價格。1 = 成功；0 = 商品編號錯、沒登入或餘額不足 */
unsigned char account_buy(unsigned char item);

#endif
