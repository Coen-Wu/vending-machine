/*
 * account.c - 帳戶資料存在 PIC18F4520 內建的資料 EEPROM
 *
 * EEPROM 配置
 *   0x20            初始化標記（EE_INIT_MARK）
 *   0x30 + 16 * i   第 i 個帳戶（0~7）：name[8]（不足補 0）、pin[4]、餘額低位元組、餘額高位元組、2 個沒用
 *                   name[0] == 0 表示這格是空的
 *
 * 登入中的帳戶編號、名稱和餘額另外放在 RAM，讀取時不必碰 EEPROM；
 * 餘額有變動才寫回，而且只寫內容不同的位元組（ee_write() 會先比較）。
 *
 * [課程外] 資料 EEPROM 的讀寫流程：PIC18F4520 datasheet DS39631 第 7 章
 */
#include "config.h"
#include "account.h"

#define EE_INIT_MARK_ADDR   0x20
#define EE_INIT_MARK        0xA7    /* 第 2 版配置（有註冊功能）；換一個值會清除所有帳戶 */
#define EE_ACCOUNT_BASE     0x30
#define EE_ACCOUNT_SIZE     16
#define EE_NAME_OFFSET      0
#define EE_PIN_OFFSET       8
#define EE_BALANCE_OFFSET   12

#define EMPTY_SLOT_MARK     0x00
#define NO_ACCOUNT          0xFF    /* current_account 的值：沒有人登入 */

static unsigned char current_account = NO_ACCOUNT;
static unsigned int  current_balance;
static char current_name[ACC_NAME_LEN + 1];

/* 讀 EEPROM 一個位元組 */
static unsigned char ee_read(unsigned char addr)
{
    EEADR = addr;
    EECON1bits.EEPGD = 0;       /* 選資料 EEPROM */
    EECON1bits.CFGS = 0;
    EECON1bits.RD = 1;
    return EEDATA;
}

/* 寫 EEPROM 一個位元組（約 4 ms，會等寫完）；內容相同就不寫，減少耗損 */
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
    INTCONbits.GIE = 0;         /* 解鎖序列中間不能被中斷 */
    EECON2 = 0x55;
    EECON2 = 0xAA;
    EECON1bits.WR = 1;
    INTCONbits.GIE = gie_saved;
    while (EECON1bits.WR);
    EECON1bits.WREN = 0;
}

/* 第 slot 個帳戶在 EEPROM 的起始位址 */
static unsigned char account_addr(unsigned char slot)
{
    return (unsigned char)(EE_ACCOUNT_BASE + slot * EE_ACCOUNT_SIZE);
}

/* 這格有沒有帳戶（0x00 或沒寫過的 0xFF 都算空） */
static unsigned char slot_used(unsigned char slot)
{
    unsigned char first = ee_read(account_addr(slot) + EE_NAME_OFFSET);
    return first != EMPTY_SLOT_MARK && first != 0xFF;
}

/* EEPROM 裡 len 個位元組的欄位（不足補 0）是否等於字串 s */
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

/* 把 s 補 0 到 len 個位元組寫進 EEPROM，從第 from 個位元組開始寫 */
static void ee_write_padded(unsigned char addr, const char *s, unsigned char from, unsigned char len)
{
    unsigned char i, c, string_ended = 0;

    for (i = 0; i < len; i++) {
        c = string_ended ? '\0' : (unsigned char)s[i];
        if (c == '\0') string_ended = 1;
        if (i >= from) ee_write(addr + i, c);
    }
}

/* 名稱是否為 1~8 個 A-Z、0-9（bt.c 已經轉成大寫） */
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

/* PIN 是否剛好 4 位數字 */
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

/* 把登入者的餘額寫回 EEPROM */
static void save_balance(void)
{
    unsigned char addr = account_addr(current_account) + EE_BALANCE_OFFSET;
    ee_write(addr, (unsigned char)(current_balance & 0xFF));
    ee_write(addr + 1, (unsigned char)(current_balance >> 8));
}

/* 登入第 slot 個帳戶：把餘額和名稱讀進 RAM */
static void load_account(unsigned char slot)
{
    unsigned char i, base = account_addr(slot);

    current_account = slot;
    current_balance = ((unsigned int)ee_read(base + EE_BALANCE_OFFSET + 1) << 8)
                      | ee_read(base + EE_BALANCE_OFFSET);
    for (i = 0; i < ACC_NAME_LEN; i++) current_name[i] = (char)ee_read(base + EE_NAME_OFFSET + i);
    current_name[ACC_NAME_LEN] = '\0';
}

/* 開機時呼叫：登出；初始化標記不對（新晶片或舊格式）就清空所有帳戶 */
void account_init(void)
{
    unsigned char slot;

    current_account = NO_ACCOUNT;
    if (ee_read(EE_INIT_MARK_ADDR) == EE_INIT_MARK) return;

    for (slot = 0; slot < ACC_MAX_ACCOUNTS; slot++) {
        ee_write(account_addr(slot) + EE_NAME_OFFSET, EMPTY_SLOT_MARK);
    }
    ee_write(EE_INIT_MARK_ADDR, EE_INIT_MARK);  /* 最後才寫，清到一半斷電的話下次開機會重做 */
}

/* 註冊：檢查格式和重複名稱，找空格寫入，成功後直接登入 */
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
    ee_write(base + EE_NAME_OFFSET, (unsigned char)name[0]);   /* 最後才寫：全部寫完這格才算有帳戶 */

    load_account(free_slot);
    return ACC_REG_OK;
}

/* 數目前有幾個帳戶（管理者模式顯示用） */
unsigned char account_count(void)
{
    unsigned char slot, n = 0;
    for (slot = 0; slot < ACC_MAX_ACCOUNTS; slot++) {
        if (slot_used(slot)) n++;
    }
    return n;
}

/* 找名稱和 PIN 都相符的帳戶並登入 */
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

/* 登出：只清 RAM，EEPROM 裡的餘額早就寫好了 */
void account_logout(void)
{
    current_account = NO_ACCOUNT;
}

/* 目前有沒有人登入 */
unsigned char account_is_logged_in(void)
{
    return current_account != NO_ACCOUNT;
}

/* 登入者名稱 */
const char *account_name(void)
{
    return account_is_logged_in() ? current_name : "";
}

/* 登入者餘額 */
unsigned int account_balance(void)
{
    return account_is_logged_in() ? current_balance : 0u;
}

/* 存錢，並寫回 EEPROM；超過上限就整筆拒收 */
unsigned char account_add(unsigned int amount)
{
    if (!account_is_logged_in() || amount == 0u) return 0;
    if (amount > ACC_BAL_MAX - current_balance) return 0;
    current_balance += amount;
    save_balance();
    return 1;
}

/* 扣錢，並寫回 EEPROM */
unsigned char account_deduct(unsigned int amount)
{
    if (!account_is_logged_in() || current_balance < amount) return 0;
    current_balance -= amount;
    save_balance();
    return 1;
}

/* 商品 1~4 的價格 */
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

/* 用帳戶餘額買商品：扣掉價格（出貨由 machine.c 負責） */
unsigned char account_buy(unsigned char item)
{
    unsigned int price = account_item_price(item);
    if (price == 0u) return 0;
    return account_deduct(price);
}
