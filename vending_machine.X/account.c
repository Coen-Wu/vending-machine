/*
 * account.c - accounts in data EEPROM
 *
 * EEPROM layout
 *   0x20            init mark (EE_INIT_MARK)
 *   0x30 + 16 * i   slot i (0..7): name[8] (0-padded), pin[4], balance low, balance high, 2 unused
 *                   name[0] == 0 marks an empty slot
 *
 * [off-syllabus] Data EEPROM: PIC18F4520 datasheet DS39631, chapter 7
 */
#include "config.h"
#include "account.h"

#define EE_INIT_MARK_ADDR   0x20
#define EE_INIT_MARK        0xA7    /* layout v2 (registration); change to wipe all accounts */
#define EE_ACCOUNT_BASE     0x30
#define EE_ACCOUNT_SIZE     16
#define EE_NAME_OFFSET      0
#define EE_PIN_OFFSET       8
#define EE_BALANCE_OFFSET   12

#define EMPTY_SLOT_MARK     0x00
#define NO_ACCOUNT          0xFF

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

static unsigned char account_addr(unsigned char slot)
{
    return (unsigned char)(EE_ACCOUNT_BASE + slot * EE_ACCOUNT_SIZE);
}

static unsigned char slot_used(unsigned char slot)
{
    unsigned char first = ee_read(account_addr(slot) + EE_NAME_OFFSET);
    return first != EMPTY_SLOT_MARK && first != 0xFF;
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

/* Writes s 0-padded to `len` bytes, starting at index `from`. */
static void ee_write_padded(unsigned char addr, const char *s, unsigned char from, unsigned char len)
{
    unsigned char i, c, string_ended = 0;

    for (i = 0; i < len; i++) {
        c = string_ended ? '\0' : (unsigned char)s[i];
        if (c == '\0') string_ended = 1;
        if (i >= from) ee_write(addr + i, c);
    }
}

static unsigned char is_valid_name(const char *s)
{
    unsigned char len = 0;
    while (*s) {
        if (len >= ACC_NAME_LEN) return 0;
        if (!((*s >= 'A' && *s <= 'Z') || (*s >= '0' && *s <= '9'))) return 0;
        len++;
        s++;
    }
    return len > 0;
}

static unsigned char is_valid_pin(const char *s)
{
    unsigned char len = 0;
    while (*s) {
        if (len >= ACC_PIN_LEN || *s < '0' || *s > '9') return 0;
        len++;
        s++;
    }
    return len == ACC_PIN_LEN;
}

static void save_balance(void)
{
    unsigned char addr = account_addr(current_account) + EE_BALANCE_OFFSET;
    ee_write(addr, (unsigned char)(current_balance & 0xFF));
    ee_write(addr + 1, (unsigned char)(current_balance >> 8));
}

static void load_account(unsigned char slot)
{
    unsigned char i, base = account_addr(slot);

    current_account = slot;
    current_balance = ((unsigned int)ee_read(base + EE_BALANCE_OFFSET + 1) << 8)
                      | ee_read(base + EE_BALANCE_OFFSET);
    for (i = 0; i < ACC_NAME_LEN; i++) current_name[i] = (char)ee_read(base + EE_NAME_OFFSET + i);
    current_name[ACC_NAME_LEN] = '\0';
}

void account_init(void)
{
    unsigned char slot;

    current_account = NO_ACCOUNT;
    if (ee_read(EE_INIT_MARK_ADDR) == EE_INIT_MARK) return;

    for (slot = 0; slot < ACC_MAX_ACCOUNTS; slot++) {
        ee_write(account_addr(slot) + EE_NAME_OFFSET, EMPTY_SLOT_MARK);
    }
    ee_write(EE_INIT_MARK_ADDR, EE_INIT_MARK);  /* last, so an interrupted init reruns */
}

unsigned char account_register(const char *name, const char *pin)
{
    unsigned char slot, base, free_slot = NO_ACCOUNT;

    if (!is_valid_name(name) || !is_valid_pin(pin)) return ACC_REG_BAD_FORMAT;

    for (slot = 0; slot < ACC_MAX_ACCOUNTS; slot++) {
        if (!slot_used(slot)) {
            if (free_slot == NO_ACCOUNT) free_slot = slot;
        } else if (ee_field_equals(account_addr(slot) + EE_NAME_OFFSET, name, ACC_NAME_LEN)) {
            return ACC_REG_NAME_TAKEN;
        }
    }
    if (free_slot == NO_ACCOUNT) return ACC_REG_FULL;

    base = account_addr(free_slot);
    ee_write_padded(base + EE_NAME_OFFSET, name, 1, ACC_NAME_LEN);
    ee_write_padded(base + EE_PIN_OFFSET, pin, 0, ACC_PIN_LEN);
    ee_write(base + EE_BALANCE_OFFSET, 0);
    ee_write(base + EE_BALANCE_OFFSET + 1, 0);
    ee_write(base + EE_NAME_OFFSET, (unsigned char)name[0]);   /* last: slot counts as used only when complete */

    load_account(free_slot);
    return ACC_REG_OK;
}

unsigned char account_count(void)
{
    unsigned char slot, n = 0;
    for (slot = 0; slot < ACC_MAX_ACCOUNTS; slot++) {
        if (slot_used(slot)) n++;
    }
    return n;
}

unsigned char account_login(const char *name, const char *pin)
{
    unsigned char slot, base;

    for (slot = 0; slot < ACC_MAX_ACCOUNTS; slot++) {
        if (!slot_used(slot)) continue;
        base = account_addr(slot);
        if (ee_field_equals(base + EE_NAME_OFFSET, name, ACC_NAME_LEN)
                && ee_field_equals(base + EE_PIN_OFFSET, pin, ACC_PIN_LEN)) {
            load_account(slot);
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
