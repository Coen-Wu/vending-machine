/*
 * account.h - user accounts (name, PIN, balance) stored in data EEPROM 0x20..0xFF
 * Main-loop only: balance changes write EEPROM (~4 ms per byte).
 */
#ifndef ACCOUNT_H
#define ACCOUNT_H

#define ITEM_COUNT      4
#define PRICE_ITEM1     10u
#define PRICE_ITEM2     10u
#define PRICE_ITEM3     20u
#define PRICE_ITEM4     20u

#define ACC_COUNT       3       /* defaults in account.c */
#define ACC_NAME_LEN    8
#define ACC_PIN_LEN     4
#define ACC_BAL_MAX     9999u

/* Writes the default accounts if EEPROM is blank. Called by bt_init(). */
void account_init(void);

/* 1 = logged in (replaces any current login); 0 = wrong name/PIN, state unchanged */
unsigned char account_login(const char *name, const char *pin);
void account_logout(void);
unsigned char account_is_logged_in(void);
const char *account_name(void);         /* "" when logged out */

unsigned int account_balance(void);     /* 0 when logged out */
/* 1 = done; 0 = logged out, zero amount, or would exceed ACC_BAL_MAX */
unsigned char account_add(unsigned int amount);
/* 1 = done; 0 = logged out or insufficient balance */
unsigned char account_deduct(unsigned int amount);

unsigned int account_item_price(unsigned char item);   /* item 1..ITEM_COUNT, else 0 */
/* Deducts the item's price. 1 = done; 0 = bad item, logged out, or insufficient */
unsigned char account_buy(unsigned char item);

#endif
