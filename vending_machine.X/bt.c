/*
 * bt.c - HM-10 藍牙指令（負責：林勁博）
 *
 * 接線：PIC RC6 (TX, 25 腳) -> HM-10 RXD；PIC RC7 (RX, 26 腳) <- HM-10 TXD
 * Fosc = 8 MHz；EUSART 9600 8N1（HM-10 出廠設定）
 *
 * 收：ISR 只把字放進 rx_buf（環形 buffer），bt_task() 在主迴圈拿出來組成一行再解析。
 * 送：回覆先放進 tx_buf，bt_task() 每次看 TXIF（TXREG 空了）就送一個字，不會卡住主迴圈。
 * rx_head 只有 ISR 改、rx_tail 只有主迴圈改，都是 1 byte，所以不用關中斷。
 */
#include "config.h"
#include <string.h>
#include <stdio.h>
#include "bt.h"
#include "account.h"

extern unsigned char machine_is_busy(void);     /* main.c 提供：出貨中回傳 1 */

#define RX_SIZE     64      /* 必須是 2 的次方：index 用 & (SIZE - 1) 繞回 0 */
#define TX_SIZE     64
#define LINE_MAX    24      /* 一行最多 24 字，例如 "LOGIN,GUEST,0000" */

static volatile unsigned char rx_buf[RX_SIZE];
static volatile unsigned char rx_head;          /* ISR 寫到哪 */
static volatile unsigned char rx_tail;          /* 主迴圈讀到哪 */
static unsigned char tx_buf[TX_SIZE];
static unsigned char tx_head, tx_tail;

static char line[LINE_MAX + 1];                 /* 正在組的這一行 */
static unsigned char line_len;
static unsigned char line_too_long;

static unsigned char ev_login, ev_logout, ev_buy, ev_balance;

/* ---------------- 送 ---------------- */

void bt_send(const char *s)
{
    unsigned char next;
    while (*s) {
        next = (tx_head + 1) & (TX_SIZE - 1);
        if (next == tx_tail) return;            /* 滿了：後面的字丟掉 */
        tx_buf[tx_head] = (unsigned char)*s;
        tx_head = next;
        s++;
    }
}

/* 回 "OK,BAL=xxx" */
static void reply_balance(void)
{
    char buf[16];
    sprintf(buf, "OK,BAL=%u\r\n", account_balance());
    bt_send(buf);
}

/* ---------------- 解析 ---------------- */

/* 把 s 的第一個逗號換成 '\0'，回傳逗號後面；沒有逗號回傳 0 */
static char *split(char *s)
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

/* s 是 1..4 位數字就把值放進 *out 回傳 1，否則回傳 0（atoi 遇到 "abc" 會回 0，分不出來） */
static unsigned char parse_num(const char *s, unsigned int *out)
{
    unsigned char n = 0;
    unsigned int v = 0;
    while (*s) {
        if (*s < '0' || *s > '9' || n >= 4) return 0;
        v = v * 10u + (unsigned int)(*s - '0');
        n++;
        s++;
    }
    if (n == 0) return 0;
    *out = v;
    return 1;
}

/* 處理完整的一行（已經轉大寫、沒有換行字元） */
static void run_line(void)
{
    char *arg;
    unsigned int n;

    if (strncmp(line, "LOGIN,", 6) == 0) {
        arg = split(&line[6]);                  /* line[6..] = 名字，arg = PIN */
        if (arg != 0 && account_login(&line[6], arg)) {
            ev_login = 1;
            ev_balance = 1;
            reply_balance();
        } else {
            bt_send("ERR\r\n");
        }
    } else if (strncmp(line, "BUY,", 4) == 0) {
        if (!parse_num(&line[4], &n) || n == 0u || n > ITEM_COUNT || !account_is_logged_in()) {
            bt_send("ERR\r\n");
        } else if (machine_is_busy()) {
            bt_send("BUSY\r\n");
        } else if (account_buy((unsigned char)n)) {
            ev_buy = (unsigned char)n;
            ev_balance = 1;
            reply_balance();
        } else {
            bt_send("ERR\r\n");                 /* 編號錯或錢不夠 */
        }
    } else if (strncmp(line, "ADD,", 4) == 0) {
        if (parse_num(&line[4], &n) && account_add(n)) {
            ev_balance = 1;
            reply_balance();
        } else {
            bt_send("ERR\r\n");
        }
    } else if (strcmp(line, "BAL") == 0) {
        if (account_is_logged_in()) reply_balance();
        else bt_send("ERR\r\n");
    } else if (strcmp(line, "LOGOUT") == 0) {
        if (account_is_logged_in()) {
            account_logout();
            ev_logout = 1;
        }
        bt_send("OK\r\n");
    } else {
        bt_send("ERR\r\n");
    }
}

/* line 結尾是 s 回傳 1 */
static unsigned char line_ends_with(const char *s)
{
    unsigned char n = (unsigned char)strlen(s);
    if (line_len < n) return 0;
    return strcmp(&line[line_len - n], s) == 0;
}

/* 收到一個字 */
static void rx_char(unsigned char c)
{
    if (c == '\r') return;
    if (c == '\n') {
        if (line_too_long) bt_send("ERR\r\n");
        else if (line_len > 0) run_line();
        line_len = 0;
        line_too_long = 0;
        return;
    }

    if (c >= 'a' && c <= 'z') c = c - 'a' + 'A';       /* 統一轉大寫 */
    if (line_len >= LINE_MAX) {                         /* 太長：清掉繼續收，換行時回 ERR */
        line_len = 0;
        line_too_long = 1;
    }
    line[line_len++] = (char)c;
    line[line_len] = '\0';

    /* HM-10 自己的通知沒有換行，只能看結尾（AT+NOTI1 才會送） */
    if (line_ends_with("OK+CONN") || line_ends_with("OK+SET:1")) {
        line_len = 0;                                   /* 連上了：丟掉之前的雜訊 */
        line_too_long = 0;
    } else if (line_ends_with("OK+LOST")) {             /* 手機斷線 = 登出 */
        line_len = 0;
        line_too_long = 0;
        if (account_is_logged_in()) {
            account_logout();
            ev_logout = 1;
        }
    }
}

/* ---------------- 對外 ---------------- */

void bt_init(void)
{
    /* baud = Fosc / (4 * (SPBRG + 1))   (BRG16 = 1, BRGH = 1)
     * 8 MHz、9600：SPBRG = 8000000 / (4 * 9600) - 1 = 207.3 -> 207，實際 9615 baud，誤差 +0.16 % */
    TRISCbits.TRISC6 = 1;       /* EUSART 規定 TX、RX 的 TRIS 都設 1，SPEN 會接管 */
    TRISCbits.TRISC7 = 1;
    TXSTAbits.SYNC = 0;         /* 非同步 */
    BAUDCONbits.BRG16 = 1;      /* 16-bit baud 產生器 */
    TXSTAbits.BRGH = 1;         /* 高速 */
    SPBRGH = 0;
    SPBRG = 207;
    RCSTAbits.SPEN = 1;         /* 開 serial port */
    TXSTAbits.TXEN = 1;
    RCSTAbits.CREN = 1;         /* 連續接收 */
    PIE1bits.TXIE = 0;          /* 送用輪詢 TXIF，不用中斷 */
    PIE1bits.RCIE = 1;          /* 收用中斷；優先權 RCIP 在 isr.c 設 */

    rx_head = 0;
    rx_tail = 0;
    tx_head = 0;
    tx_tail = 0;
    line_len = 0;
    line_too_long = 0;

    account_init();

    /* HM-10 開機要一點時間才收 AT 指令；開通知後手機連上 / 斷線時 HM-10 會送 OK+CONN / OK+LOST。
     * 這個設定 HM-10 會記住，送一次就夠，每次開機再送一次比較保險 */
    __delay_ms(300);
    bt_send("AT+NOTI1");
}

void bt_rx_isr(void)
{
    unsigned char c, next;

    if (RCSTAbits.OERR) {       /* 溢位：要把 CREN 關掉再開才會繼續收 */
        RCSTAbits.CREN = 0;
        RCSTAbits.CREN = 1;
    }
    c = RCREG;                  /* 讀 RCREG 會清掉 RCIF */
    next = (rx_head + 1) & (RX_SIZE - 1);
    if (next != rx_tail) {      /* 滿了就丟掉這個字 */
        rx_buf[rx_head] = c;
        rx_head = next;
    }
}

void bt_task(void)
{
    unsigned char c;

    while (rx_tail != rx_head) {
        c = rx_buf[rx_tail];
        rx_tail = (rx_tail + 1) & (RX_SIZE - 1);
        rx_char(c);
    }

    /* 一次只送一個字：寫完 TXREG 後 TXIF 要過 1 個指令週期才會更新 */
    if (PIR1bits.TXIF && tx_tail != tx_head) {
        TXREG = tx_buf[tx_tail];
        tx_tail = (tx_tail + 1) & (TX_SIZE - 1);
    }
}

unsigned char bt_login_event(void)
{
    unsigned char e = ev_login;
    ev_login = 0;
    return e;
}

unsigned char bt_logout_event(void)
{
    unsigned char e = ev_logout;
    ev_logout = 0;
    return e;
}

unsigned char bt_buy_event(void)
{
    unsigned char e = ev_buy;
    ev_buy = 0;
    return e;
}

unsigned char bt_balance_event(void)
{
    unsigned char e = ev_balance;
    ev_balance = 0;
    return e;
}
