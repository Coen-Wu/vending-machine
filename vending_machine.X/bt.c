/*
 * bt.c - HM-10 藍牙指令解析（協定說明見 bt.h）
 *
 * 接線：RC6（pin 25）-> HM-10 RXD，RC7（pin 26）<- HM-10 TXD。Fosc = 8 MHz。
 * 接收：ISR -> 接收環形緩衝區 -> bt_task() 組成一行後執行指令。
 *   已扣款的 BUY 還沒被 bt_buy_event() 取走之前，輸入先留在緩衝區裡，
 *   所以 machine.c 出貨或退款之前，不會處理第二個 BUY、登出或別人的登入。
 * 傳送：回覆先放進傳送環形緩衝區，bt_task() 每次在 TXIF 為 1 時送出一個位元組，
 *   不用等傳完，主迴圈不會被卡住。
 */
#include "config.h"
#include <string.h>
#include <stdio.h>
#include "bt.h"
#include "account.h"

extern unsigned char machine_is_busy(void);

#define RX_SIZE         64      /* 必須是 2 的次方（用 & 取代取餘數） */
#define TX_SIZE         64      /* 必須是 2 的次方 */
#define LINE_MAX        24      /* 一行指令最長幾個字元 */

/* BRG16 = 1、BRGH = 1 時，baud = Fosc / (4 * (SPBRG + 1))
 * 8 MHz / (4 * 208) = 9615 baud（誤差 +0.16 %） */
#define SPBRG_9600      207

#define HM10_BOOT_MS    300     /* HM-10 上電後要等多久才能接收 AT 指令 */

static volatile unsigned char rx_ring[RX_SIZE];
static volatile unsigned char rx_head;          /* 只有 ISR 會寫 */
static volatile unsigned char rx_tail;          /* 只有主迴圈會寫 */
static unsigned char tx_ring[TX_SIZE];
static unsigned char tx_head, tx_tail;

static char line[LINE_MAX + 1];                 /* 目前正在組的一行（已轉成大寫） */
static unsigned char line_len;
static unsigned char line_overflowed;           /* 1 = 這一行太長，遇到 '\n' 時回 ERR */

static unsigned char login_event, buy_event, balance_event;

/* 把字串放進傳送緩衝區；滿了就丟掉剩下的字 */
void bt_send(const char *s)
{
    unsigned char next;
    while (*s) {
        next = (tx_head + 1) & (TX_SIZE - 1);
        if (next == tx_tail) return;
        tx_ring[tx_head] = (unsigned char)*s;
        tx_head = next;
        s++;
    }
}

/* 回覆一行文字（自動加上 "\r\n"） */
static void reply(const char *s)
{
    bt_send(s);
    bt_send("\r\n");
}

/* 回覆 OK,BAL=<目前餘額> */
static void reply_balance(void)
{
    char buf[16];
    sprintf(buf, "OK,BAL=%u\r\n", account_balance());
    bt_send(buf);
}

/* 把第一個 ',' 換成 '\0'，回傳逗號後面的字串；沒有逗號回傳 0 */
static char *split_at_comma(char *s)
{
    while (*s) {
        if (*s == ',') {
            *s = '\0';
            return s + 1;
        }
        s++;
    }
    return 0;
}

/* 解析 1~4 位的十進位數字；有其他字元或位數不對回傳 0 */
static unsigned char parse_number(const char *s, unsigned int *value)
{
    unsigned char digits = 0;
    unsigned int v = 0;
    while (*s) {
        if (*s < '0' || *s > '9' || digits >= 4) return 0;
        v = v * 10u + (unsigned int)(*s - '0');
        digits++;
        s++;
    }
    if (digits == 0) return 0;
    *value = v;
    return 1;
}

/* 登出。不產生事件：machine.c 會自己問 account_is_logged_in() */
static void do_logout(void)
{
    account_logout();
}

/* REG,<name>,<pin>：註冊新帳戶，成功就直接登入 */
static void cmd_register(char *args)
{
    char *pin = split_at_comma(args);
    unsigned char result = (pin == 0) ? ACC_REG_BAD_FORMAT : account_register(args, pin);

    switch (result) {
    case ACC_REG_OK:
        login_event = 1;
        balance_event = 1;
        reply_balance();
        break;
    case ACC_REG_NAME_TAKEN:
        reply("ERR,TAKEN");
        break;
    case ACC_REG_FULL:
        reply("ERR,FULL");
        break;
    default:
        reply("ERR");
        break;
    }
}

/* LOGIN,<name>,<pin>：登入，會取代目前登入的人 */
static void cmd_login(char *args)
{
    char *pin = split_at_comma(args);
    if (pin != 0 && account_login(args, pin)) {
        login_event = 1;
        balance_event = 1;
        reply_balance();
    } else {
        reply("ERR");
    }
}

/* BUY,<item>：從帳戶扣款，再用 buy_event 通知 machine.c 出貨；出貨中回 BUSY */
static void cmd_buy(const char *args)
{
    unsigned int item;
    if (!parse_number(args, &item) || item == 0u || item > ITEM_COUNT || !account_is_logged_in()) {
        reply("ERR");
    } else if (machine_is_busy()) {
        reply("BUSY");
    } else if (account_buy((unsigned char)item)) {
        buy_event = (unsigned char)item;
        balance_event = 1;
        reply_balance();
    } else {
        reply("ERR");
    }
}

/* ADD 已停用：等於從手機免費儲值，錢只能從投幣進來。
static void cmd_add(const char *args)
{
    unsigned int amount;
    if (parse_number(args, &amount) && account_add(amount)) {
        balance_event = 1;
        reply_balance();
    } else {
        reply("ERR");
    }
}
*/

/* 依照指令開頭分派到對應的處理函式；不認得的指令回 ERR */
static void run_command(void)
{
    if (strncmp(line, "REG,", 4) == 0)        cmd_register(&line[4]);
    else if (strncmp(line, "LOGIN,", 6) == 0) cmd_login(&line[6]);
    else if (strncmp(line, "BUY,", 4) == 0)   cmd_buy(&line[4]);
    /* else if (strncmp(line, "ADD,", 4) == 0)   cmd_add(&line[4]); */
    else if (strcmp(line, "BAL") == 0) {
        if (account_is_logged_in()) reply_balance();
        else reply("ERR");
    } else if (strcmp(line, "LOGOUT") == 0) {
        do_logout();
        reply("OK");
    } else {
        reply("ERR");
    }
}

/* 目前這一行是否以 s 結尾 */
static unsigned char line_ends_with(const char *s)
{
    unsigned char n = (unsigned char)strlen(s);
    if (line_len < n) return 0;
    return strcmp(&line[line_len - n], s) == 0;
}

/* 清空目前這一行 */
static void clear_line(void)
{
    line_len = 0;
    line_overflowed = 0;
}

/* 處理收到的一個位元組：組成一行，遇到 '\n' 就執行；也辨認 HM-10 的連線狀態訊息 */
static void handle_rx_byte(unsigned char c)
{
    if (c == '\r') return;
    if (c == '\n') {
        if (line_overflowed) reply("ERR");
        else if (line_len > 0) run_command();
        clear_line();
        return;
    }

    if (c >= 'a' && c <= 'z') c = c - 'a' + 'A';
    if (line_len >= LINE_MAX) {             /* 太長：從頭再收，仍然要能認出 HM-10 狀態訊息；到 '\n' 回 ERR */
        line_len = 0;
        line_overflowed = 1;
    }
    line[line_len++] = (char)c;
    line[line_len] = '\0';

    /* HM-10 的狀態訊息沒有換行（要先送 AT+NOTI1 才會出現） */
    if (line_ends_with("OK+CONN") || line_ends_with("OK+SET:1")) {
        clear_line();
    } else if (line_ends_with("OK+LOST")) {     /* 手機斷線：自動登出 */
        clear_line();
        do_logout();
    }
}

/* 設定 EUSART 9600 8N1、開接收中斷、初始化帳戶，再打開 HM-10 的連線通知 */
void bt_init(void)
{
    TRISCbits.TRISC6 = 1;       /* EUSART 規定兩支腳都設成輸入 */
    TRISCbits.TRISC7 = 1;
    TXSTAbits.SYNC = 0;
    BAUDCONbits.BRG16 = 1;
    TXSTAbits.BRGH = 1;
    SPBRGH = 0;
    SPBRG = SPBRG_9600;
    RCSTAbits.SPEN = 1;
    TXSTAbits.TXEN = 1;
    RCSTAbits.CREN = 1;
    PIE1bits.TXIE = 0;          /* 傳送用輪詢，不開中斷 */
    PIE1bits.RCIE = 1;          /* 接收中斷的優先權（RCIP）在 isr.c 設定 */

    rx_head = 0;
    rx_tail = 0;
    tx_head = 0;
    tx_tail = 0;
    clear_line();

    account_init();

    __delay_ms(HM10_BOOT_MS);
    bt_send("AT+NOTI1");        /* 讓 HM-10 送出 OK+CONN / OK+LOST */
}

/* 接收中斷：讀出 RCREG 放進環形緩衝區，滿了就丟掉；溢位錯誤時重設接收器 */
void bt_rx_isr(void)
{
    unsigned char c, next;

    if (RCSTAbits.OERR) {
        RCSTAbits.CREN = 0;
        RCSTAbits.CREN = 1;
    }
    c = RCREG;                  /* 讀取 RCREG 會清除 RCIF */
    next = (rx_head + 1) & (RX_SIZE - 1);
    if (next != rx_tail) {
        rx_ring[rx_head] = c;
        rx_head = next;
    }
}

/* 主迴圈每圈呼叫：處理收到的字元（有 BUY 等著時暫停），並送出一個待傳的位元組 */
void bt_task(void)
{
    unsigned char c;

    while (rx_tail != rx_head && !buy_event) {
        c = rx_ring[rx_tail];
        rx_tail = (rx_tail + 1) & (RX_SIZE - 1);
        handle_rx_byte(c);
    }

    /* 每次只送一個位元組：寫入 TXREG 之後，TXIF 要過一個週期才會更新 */
    if (PIR1bits.TXIF && tx_tail != tx_head) {
        TXREG = tx_ring[tx_tail];
        tx_tail = (tx_tail + 1) & (TX_SIZE - 1);
    }
}

/* 有人註冊或登入成功回傳 1，讀完清除 */
unsigned char bt_login_event(void)
{
    unsigned char e = login_event;
    login_event = 0;
    return e;
}

/* 回傳已扣款的商品編號 1~4（沒有則為 0），讀完清除 */
unsigned char bt_buy_event(void)
{
    unsigned char e = buy_event;
    buy_event = 0;
    return e;
}

/* 帳戶餘額經由藍牙改變時回傳 1，讀完清除 */
unsigned char bt_balance_event(void)
{
    unsigned char e = balance_event;
    balance_event = 0;
    return e;
}
