/*
 * account.h - user accounts (name, PIN, balance) stored in data EEPROM 0x20..0xAF
 * Main-loop only: registration and balance changes write EEPROM (~4 ms per byte).
 */
#ifndef ACCOUNT_H
#define ACCOUNT_H

#define ITEM_COUNT      4
#define PRICE_ITEM1     20u
#define PRICE_ITEM2     20u
#define PRICE_ITEM3     10u
#define PRICE_ITEM4     10u

#define ACC_MAX_ACCOUNTS    8
#define ACC_NAME_LEN        8       /* 1..8 of A-Z, 0-9 */
#define ACC_PIN_LEN         4       /* exactly 4 digits */
#define ACC_BAL_MAX         9999u

/* account_register() results */
#define ACC_REG_OK          0
#define ACC_REG_BAD_FORMAT  1
#define ACC_REG_NAME_TAKEN  2
#define ACC_REG_FULL        3

/* Clears all accounts if EEPROM is blank or holds an older layout. Called by bt_init(). */
void account_init(void);

/* Creates an account with balance 0 and logs into it. Returns ACC_REG_*. No deletion exists. */
unsigned char account_register(const char *name, const char *pin);
unsigned char account_count(void);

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
