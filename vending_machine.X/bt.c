/*
 * bt.c - HM-10 藍牙指令解析
 *
 * 接線：RC6（pin 25）-> HM-10 RXD，RC7（pin 26）<- HM-10 TXD。Fosc = 8 MHz。
 * 接收：UART 中斷把 byte 放進 rx 環形緩衝區 -> bt_task() 在主迴圈組成一行並執行指令。
 * 傳送：回覆先放進 tx 環形緩衝區，bt_task() 每圈看 TXIF，空了就送一個 byte（輪詢，不用中斷）。
 * 指令在主迴圈執行（不在 ISR 裡），因為登入、扣款要寫 EEPROM，很慢。
 */
#include "config.h"
#include <string.h>
#include <stdio.h>
#include "bt.h"
#include "account.h"

extern unsigned char machine_is_busy(void);    /* main.c：出貨中回傳 1 */

#define RX_SIZE         64      /* 必須是 2 的次方（用 & 取餘數） */
#define TX_SIZE         64      /* 必須是 2 的次方 */
#define LINE_MAX        24      /* 一行指令最長幾個字 */

/* BRG16 = 1、BRGH = 1 時 baud = Fosc / (4 * (SPBRG + 1))
 * 8 MHz / (4 * 208) = 9615 baud（誤差 +0.16 %） */
#define SPBRG_9600      207

#define HM10_BOOT_MS    300     /* 上電後等 HM-10 開機 */

static volatile unsigned char rx_ring[RX_SIZE];
static volatile unsigned char rx_head;          /* 只有 ISR 寫（放入位置） */
static volatile unsigned char rx_tail;          /* 只有主迴圈寫（取出位置） */
static unsigned char tx_ring[TX_SIZE];          /* tx 只在主迴圈用，不需要 volatile */
static unsigned char tx_head, tx_tail;          /* head == tail 代表空的 */

static char line[LINE_MAX + 1];                 /* 正在組的這一行（已轉大寫） */
static unsigned char line_len;
static unsigned char line_overflowed;           /* 1 = 這行太長，收到 '\n' 時回 ERR */

/* 給 main.c 讀的事件旗標，見 bt_*_event() */
static unsigned char login_event, logout_event, buy_event, balance_event;

/* 放進傳送緩衝區；滿了就丟掉剩下的字 */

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

/* 回覆一行（自動加 \r\n） */
static void reply(const char *s)
{
    bt_send(s);
    bt_send("\r\n");
}

/* 回覆 OK,BAL=<餘額> */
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

/* 解析 1~4 位十進位數字；有其他字元或超過 4 位回傳 0 */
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

/* 有登入才登出並發出登出事件 */
static void do_logout(void)
{
    if (account_is_logged_in()) {
        account_logout();
        logout_event = 1;
    }
}

/* REG,<name>,<pin> */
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

/* LOGIN,<name>,<pin> */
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

/* BUY,<item>：在這裡就扣款，出貨交給 main.c（buy_event） */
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

/* ADD 指令已停用：藍牙加值等於免費送錢，錢只能從投幣進來。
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

/* 收到完整一行：依開頭判斷是哪個指令 */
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

/* 目前這行是否以 s 結尾（用來找 HM-10 的狀態訊息） */
static unsigned char line_ends_with(const char *s)
{
    unsigned char n = (unsigned char)strlen(s);
    if (line_len < n) return 0;
    return strcmp(&line[line_len - n], s) == 0;
}

/* 清空正在組的這一行 */
static void clear_line(void)
{
    line_len = 0;
    line_overflowed = 0;
}

/* 處理收到的一個 byte：組成一行、遇到 '\n' 執行 */
static void handle_rx_byte(unsigned char c)
{
    if (c == '\r') return;                 /* 忽略 \r，以 \n 為準 */
    if (c == '\n') {
        if (line_overflowed) reply("ERR");
        else if (line_len > 0) run_command();
        clear_line();
        return;
    }

    if (c >= 'a' && c <= 'z') c = c - 'a' + 'A';   /* 轉大寫：指令不分大小寫 */
    if (line_len >= LINE_MAX) {             /* 太長：從頭覆蓋，仍可偵測 HM-10 狀態訊息；到 '\n' 回 ERR */
        line_len = 0;
        line_overflowed = 1;
    }
    line[line_len++] = (char)c;
    line[line_len] = '\0';

    /* HM-10 的狀態訊息沒有換行（要先送 AT+NOTI1 才會出現），所以每收一個字就檢查結尾 */
    if (line_ends_with("OK+CONN") || line_ends_with("OK+SET:1")) {
        clear_line();
    } else if (line_ends_with("OK+LOST")) {
        clear_line();
        do_logout();
    }
}

/* 設定 EUSART 9600 baud、開接收中斷，等 HM-10 開機後打開連線通知 */
void bt_init(void)
{
    TRISCbits.TRISC6 = 1;       /* datasheet 規定 RC6、RC7 都設成輸入，由 EUSART 接管 */
    TRISCbits.TRISC7 = 1;
    TXSTAbits.SYNC = 0;         /* 非同步模式 */
    BAUDCONbits.BRG16 = 1;
    TXSTAbits.BRGH = 1;
    SPBRGH = 0;
    SPBRG = SPBRG_9600;
    RCSTAbits.SPEN = 1;
    TXSTAbits.TXEN = 1;
    RCSTAbits.CREN = 1;
    PIE1bits.TXIE = 0;          /* 傳送用輪詢 */
    PIE1bits.RCIE = 1;          /* 接收中斷；優先權（低）在 isr.c 設定 */

    rx_head = 0;
    rx_tail = 0;
    tx_head = 0;
    tx_tail = 0;
    clear_line();

    account_init();

    __delay_ms(HM10_BOOT_MS);
    bt_send("AT+NOTI1");        /* 開啟 OK+CONN / OK+LOST 連線通知 */
}

/* UART 接收中斷：讀 RCREG 放進 rx 緩衝區，滿了就丟掉 */
void bt_rx_isr(void)
{
    unsigned char c, next;

    if (RCSTAbits.OERR) {       /* 溢位錯誤：關開 CREN 才能繼續收 */
        RCSTAbits.CREN = 0;
        RCSTAbits.CREN = 1;
    }
    c = RCREG;                  /* 讀 RCREG 會清掉 RCIF */
    next = (rx_head + 1) & (RX_SIZE - 1);
    if (next != rx_tail) {
        rx_ring[rx_head] = c;
        rx_head = next;
    }
}

/* 主迴圈呼叫：處理所有收到的 byte，再送出一個待傳 byte */
void bt_task(void)
{
    unsigned char c;

    while (rx_tail != rx_head) {
        c = rx_ring[rx_tail];
        rx_tail = (rx_tail + 1) & (RX_SIZE - 1);
        handle_rx_byte(c);
    }

    /* 每次只送一個 byte：寫 TXREG 後 TXIF 要過一個指令週期才會更新 */
    if (PIR1bits.TXIF && tx_tail != tx_head) {
        TXREG = tx_ring[tx_tail];
        tx_tail = (tx_tail + 1) & (TX_SIZE - 1);
    }
}

/* 以下四個：讀出事件後清掉，同一個事件只會被處理一次 */
unsigned char bt_login_event(void)
{
    unsigned char e = login_event;
    login_event = 0;
    return e;
}

unsigned char bt_logout_event(void)
{
    unsigned char e = logout_event;
    logout_event = 0;
    return e;
}

unsigned char bt_buy_event(void)
{
    unsigned char e = buy_event;
    buy_event = 0;
    return e;
}

unsigned char bt_balance_event(void)
{
    unsigned char e = balance_event;
    balance_event = 0;
    return e;
}
