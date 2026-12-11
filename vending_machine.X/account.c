/*
 * account.c - 帳戶，資料存在 PIC 內建 EEPROM（負責：林勁博）
 *
 * EEPROM 配置（account 用 0x20..0xFF）
 *   0x20          : 標記 EE_MAGIC。不是這個值 = EEPROM 是空的 -> 寫入預設帳戶
 *   0x30 + 16 * i : 第 i 個帳戶（i = 0..ACC_COUNT-1，最多 13 個）
 *       +0  .. +7  名字，不足 8 字補 0
 *       +8  .. +11 PIN，4 個 ASCII 數字
 *       +12, +13   餘額，低位元組、高位元組
 *
 * 登入後把餘額複製一份在 RAM（cur_bal），每次改都立刻寫回 EEPROM，
 * 所以隨時斷電，重開後餘額就是最後一次成功的結果。
 *
 * [課外] Data EEPROM：PIC18F4520 datasheet (DS39631) 第 7 章
 *        用到 EEADR（位址）、EEDATA（資料）、EECON1（控制）、EECON2（解鎖）
 */
#include "config.h"
#include "account.h"

#define EE_MAGIC_ADDR   0x20
#define EE_MAGIC        0xA6    /* 改了預設帳戶就換一個值，下次開機會重寫全部帳戶 */
#define EE_ACC_BASE     0x30
#define EE_ACC_SIZE     16
#define EE_NAME         0       /* 帳戶裡各欄位的偏移 */
#define EE_PIN          8
#define EE_BAL          12

#define NO_ACCOUNT      0xFF

/* 預設帳戶：只有 EEPROM 是空的時候才會寫進去 */
static const char def_name[ACC_COUNT][ACC_NAME_LEN + 1] = { "COEN", "BILL", "GUEST" };
static const char def_pin[ACC_COUNT][ACC_PIN_LEN + 1]   = { "1234", "5678", "0000" };
static const unsigned int def_bal[ACC_COUNT]            = { 100u,   50u,    0u };

static unsigned char cur = NO_ACCOUNT;          /* 目前登入的帳戶編號 */
static unsigned int  cur_bal;                   /* 目前帳戶餘額（RAM 副本） */
static char cur_name[ACC_NAME_LEN + 1];

/* [課外] 讀 EEPROM 一個 byte */
static unsigned char ee_read(unsigned char addr)
{
    EEADR = addr;
    EECON1bits.EEPGD = 0;       /* 0 = data EEPROM（1 是 flash） */
    EECON1bits.CFGS = 0;        /* 0 = 不是 config 區 */
    EECON1bits.RD = 1;          /* 開始讀，下一個指令週期 EEDATA 就好了 */
    return EEDATA;
}

/* [課外] 寫 EEPROM 一個 byte，等寫完才回來（約 4 ms） */
static void ee_write(unsigned char addr, unsigned char data)
{
    unsigned char gie;

    if (ee_read(addr) == data) return;  /* 一樣就不寫：EEPROM 每格約可寫 100 萬次 */

    EEADR = addr;
    EEDATA = data;
    EECON1bits.EEPGD = 0;
    EECON1bits.CFGS = 0;
    EECON1bits.WREN = 1;        /* 允許寫入 */
    gie = INTCONbits.GIE;       /* IPEN = 1 時 GIE 就是 GIEH，關掉 = 高低優先全擋 */
    INTCONbits.GIE = 0;
    EECON2 = 0x55;              /* datasheet 規定的解鎖順序：55、AA、WR = 1， */
    EECON2 = 0xAA;              /* 中間不能被中斷打斷，所以前後關中斷（只關幾個指令） */
    EECON1bits.WR = 1;
    INTCONbits.GIE = gie;
    while (EECON1bits.WR);      /* 硬體寫完會自己把 WR 清 0 */
    EECON1bits.WREN = 0;
}

/* 第 i 個帳戶在 EEPROM 的起始位址 */
static unsigned char acc_addr(unsigned char i)
{
    return (unsigned char)(EE_ACC_BASE + i * EE_ACC_SIZE);
}

/* EEPROM 從 addr 開始 len 格，跟字串 s 一樣（後面補 0）回傳 1 */
static unsigned char ee_equal(unsigned char addr, const char *s, unsigned char len)
{
    unsigned char j, c, ended = 0;

    for (j = 0; j < len; j++) {
        c = ended ? '\0' : s[j];
        if (c == '\0') ended = 1;
        if (ee_read(addr + j) != c) return 0;
    }
    return ended || s[len] == '\0';     /* s 比 len 長也算不一樣 */
}

/* 把 RAM 的餘額寫回 EEPROM */
static void save_balance(void)
{
    unsigned char a = acc_addr(cur) + EE_BAL;
    ee_write(a, (unsigned char)(cur_bal & 0xFF));
    ee_write(a + 1, (unsigned char)(cur_bal >> 8));
}

void account_init(void)
{
    unsigned char i, j, a;

    cur = NO_ACCOUNT;
    if (ee_read(EE_MAGIC_ADDR) == EE_MAGIC) return;     /* 已經有資料 */

    for (i = 0; i < ACC_COUNT; i++) {
        a = acc_addr(i);
        for (j = 0; j < ACC_NAME_LEN; j++) ee_write(a + EE_NAME + j, def_name[i][j]);
        for (j = 0; j < ACC_PIN_LEN; j++)  ee_write(a + EE_PIN + j, def_pin[i][j]);
        ee_write(a + EE_BAL, (unsigned char)(def_bal[i] & 0xFF));
        ee_write(a + EE_BAL + 1, (unsigned char)(def_bal[i] >> 8));
    }
    ee_write(EE_MAGIC_ADDR, EE_MAGIC);  /* 最後才寫標記：寫到一半斷電，下次會重來 */
}

unsigned char account_login(const char *name, const char *pin)
{
    unsigned char i, j, a;

    for (i = 0; i < ACC_COUNT; i++) {
        a = acc_addr(i);
        if (ee_equal(a + EE_NAME, name, ACC_NAME_LEN) && ee_equal(a + EE_PIN, pin, ACC_PIN_LEN)) {
            cur = i;
            cur_bal = ((unsigned int)ee_read(a + EE_BAL + 1) << 8) | ee_read(a + EE_BAL);
            for (j = 0; j < ACC_NAME_LEN; j++) cur_name[j] = (char)ee_read(a + EE_NAME + j);
            cur_name[ACC_NAME_LEN] = '\0';
            return 1;
        }
    }
    return 0;
}

void account_logout(void)
{
    cur = NO_ACCOUNT;
}

unsigned char account_is_logged_in(void)
{
    return cur != NO_ACCOUNT;
}

const char *account_name(void)
{
    return (cur != NO_ACCOUNT) ? cur_name : "";
}

unsigned int account_balance(void)
{
    return (cur != NO_ACCOUNT) ? cur_bal : 0u;
}

unsigned char account_add(unsigned int amount)
{
    if (cur == NO_ACCOUNT || amount == 0u) return 0;
    if (amount > ACC_BAL_MAX - cur_bal) return 0;      /* 這樣寫不會溢位 */
    cur_bal += amount;
    save_balance();
    return 1;
}

unsigned char account_deduct(unsigned int amount)
{
    if (cur == NO_ACCOUNT || cur_bal < amount) return 0;
    cur_bal -= amount;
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
    unsigned int p = account_item_price(item);
    if (p == 0u) return 0;
    return account_deduct(p);
}
