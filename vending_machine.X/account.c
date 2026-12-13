/*
 * account.c - accounts in data EEPROM
 *
 * EEPROM layout
 *   0x20            init mark (EE_INIT_MARK)
 *   0x30 + 16 * i   account i: name[8] (0-padded), pin[4], balance low, balance high
 *
 * [off-syllabus] Data EEPROM: PIC18F4520 datasheet DS39631, chapter 7
 */
#include "config.h"
#include "account.h"

#define EE_INIT_MARK_ADDR   0x20
#define EE_INIT_MARK        0xA6    /* change to force re-writing the defaults */
#define EE_ACCOUNT_BASE     0x30
#define EE_ACCOUNT_SIZE     16
#define EE_NAME_OFFSET      0
#define EE_PIN_OFFSET       8
#define EE_BALANCE_OFFSET   12

#define NO_ACCOUNT          0xFF

static const char default_name[ACC_COUNT][ACC_NAME_LEN + 1] = { "COEN", "BILL", "GUEST" };
static const char default_pin[ACC_COUNT][ACC_PIN_LEN + 1]   = { "1234", "5678", "0000" };
static const unsigned int default_balance[ACC_COUNT]        = { 100u,   50u,    0u };

static unsigned char current_account = NO_ACCOUNT;
static unsigned int  current_balance;
static char current_name[ACC_NAME_LEN + 1];

static unsigned char ee_read(unsigned char addr)
{
    EEADR = addr;
    EECON1bits.EEPGD = 0;       /* data EEPROM */
    EECON1bits.CFGS = 0;
    EECON1bits.RD = 1;
    return EEDATA;
}

static void ee_write(unsigned char addr, unsigned char data)
{
    unsigned char gie_saved;

    if (ee_read(addr) == data) return;

    EEADR = addr;
    EEDATA = data;
    EECON1bits.EEPGD = 0;
    EECON1bits.CFGS = 0;
    EECON1bits.WREN = 1;
    gie_saved = INTCONbits.GIE;
    INTCONbits.GIE = 0;         /* unlock sequence must not be interrupted */
    EECON2 = 0x55;
    EECON2 = 0xAA;
    EECON1bits.WR = 1;
    INTCONbits.GIE = gie_saved;
    while (EECON1bits.WR);
    EECON1bits.WREN = 0;
}

static unsigned char account_addr(unsigned char index)
{
    return (unsigned char)(EE_ACCOUNT_BASE + index * EE_ACCOUNT_SIZE);
}

/* EEPROM field of `len` bytes equals string s (field is 0-padded) */
static unsigned char ee_field_equals(unsigned char addr, const char *s, unsigned char len)
{
    unsigned char i, expected, string_ended = 0;

    for (i = 0; i < len; i++) {
        expected = string_ended ? '\0' : s[i];
        if (expected == '\0') string_ended = 1;
        if (ee_read(addr + i) != expected) return 0;
    }
    return string_ended || s[len] == '\0';
}

static void save_balance(void)
{
    unsigned char addr = account_addr(current_account) + EE_BALANCE_OFFSET;
    ee_write(addr, (unsigned char)(current_balance & 0xFF));
    ee_write(addr + 1, (unsigned char)(current_balance >> 8));
}

void account_init(void)
{
    unsigned char i, j, base;

    current_account = NO_ACCOUNT;
    if (ee_read(EE_INIT_MARK_ADDR) == EE_INIT_MARK) return;

    for (i = 0; i < ACC_COUNT; i++) {
        base = account_addr(i);
        for (j = 0; j < ACC_NAME_LEN; j++) ee_write(base + EE_NAME_OFFSET + j, default_name[i][j]);
        for (j = 0; j < ACC_PIN_LEN; j++)  ee_write(base + EE_PIN_OFFSET + j, default_pin[i][j]);
        ee_write(base + EE_BALANCE_OFFSET, (unsigned char)(default_balance[i] & 0xFF));
        ee_write(base + EE_BALANCE_OFFSET + 1, (unsigned char)(default_balance[i] >> 8));
    }
    ee_write(EE_INIT_MARK_ADDR, EE_INIT_MARK);  /* last, so an interrupted init reruns */
}

unsigned char account_login(const char *name, const char *pin)
{
    unsigned char i, j, base;

    for (i = 0; i < ACC_COUNT; i++) {
        base = account_addr(i);
        if (ee_field_equals(base + EE_NAME_OFFSET, name, ACC_NAME_LEN)
                && ee_field_equals(base + EE_PIN_OFFSET, pin, ACC_PIN_LEN)) {
            current_account = i;
            current_balance = ((unsigned int)ee_read(base + EE_BALANCE_OFFSET + 1) << 8)
                              | ee_read(base + EE_BALANCE_OFFSET);
            for (j = 0; j < ACC_NAME_LEN; j++) current_name[j] = (char)ee_read(base + EE_NAME_OFFSET + j);
            current_name[ACC_NAME_LEN] = '\0';
            return 1;
        }
    }
    return 0;
}

void account_logout(void)
{
    current_account = NO_ACCOUNT;
}

unsigned char account_is_logged_in(void)
{
    return current_account != NO_ACCOUNT;
}

const char *account_name(void)
{
    return account_is_logged_in() ? current_name : "";
}

unsigned int account_balance(void)
{
    return account_is_logged_in() ? current_balance : 0u;
}

unsigned char account_add(unsigned int amount)
{
    if (!account_is_logged_in() || amount == 0u) return 0;
    if (amount > ACC_BAL_MAX - current_balance) return 0;
    current_balance += amount;
    save_balance();
    return 1;
}

unsigned char account_deduct(unsigned int amount)
{
    if (!account_is_logged_in() || current_balance < amount) return 0;
    current_balance -= amount;
    save_balance();
    return 1;
}

unsigned int account_item_price(unsigned char item)
{
    switch (item) {
    case 1:  return PRICE_ITEM1;
    case 2:  return PRICE_ITEM2;
    case 3:  return PRICE_ITEM3;
    case 4:  return PRICE_ITEM4;
    default: return 0u;
    }
}

unsigned char account_buy(unsigned char item)
{
    unsigned int price = account_item_price(item);
    if (price == 0u) return 0;
    return account_deduct(price);
}
