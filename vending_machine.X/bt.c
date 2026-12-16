/*
 * bt.c - HM-10 command parser
 *
 * RC6 (pin 25) -> HM-10 RXD, RC7 (pin 26) <- HM-10 TXD. Fosc = 8 MHz.
 * RX: ISR -> rx ring -> bt_task() assembles lines and runs commands. Input waits in the ring
 *     while a charged BUY has not been taken by bt_buy_event(), so no second BUY, logout or
 *     login is handled before main has dispensed or refunded it.
 * TX: replies queued in tx ring, bt_task() sends one byte whenever TXIF is set.
 */
#include "config.h"
#include <string.h>
#include <stdio.h>
#include "bt.h"
#include "account.h"

extern unsigned char machine_is_busy(void);

#define RX_SIZE         64      /* power of 2 */
#define TX_SIZE         64      /* power of 2 */
#define LINE_MAX        24

/* baud = Fosc / (4 * (SPBRG + 1)) with BRG16 = 1, BRGH = 1
 * 8 MHz / (4 * 208) = 9615 baud (+0.16 %) */
#define SPBRG_9600      207

#define HM10_BOOT_MS    300

static volatile unsigned char rx_ring[RX_SIZE];
static volatile unsigned char rx_head;          /* written by ISR only */
static volatile unsigned char rx_tail;          /* written by main only */
static unsigned char tx_ring[TX_SIZE];
static unsigned char tx_head, tx_tail;

static char line[LINE_MAX + 1];
static unsigned char line_len;
static unsigned char line_overflowed;

static unsigned char login_event, logout_event, buy_event, balance_event;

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

static void reply(const char *s)
{
    bt_send(s);
    bt_send("\r\n");
}

static void reply_balance(void)
{
    char buf[16];
    sprintf(buf, "OK,BAL=%u\r\n", account_balance());
    bt_send(buf);
}

/* Replaces the first ',' with '\0'; returns the text after it, or 0 if none. */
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

/* 1..4 decimal digits only. */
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

static void do_logout(void)
{
    if (account_is_logged_in()) {
        account_logout();
        logout_event = 1;
    }
}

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

/* ADD disabled: free top-up over BLE. Money goes in through coins only.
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

static unsigned char line_ends_with(const char *s)
{
    unsigned char n = (unsigned char)strlen(s);
    if (line_len < n) return 0;
    return strcmp(&line[line_len - n], s) == 0;
}

static void clear_line(void)
{
    line_len = 0;
    line_overflowed = 0;
}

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
    if (line_len >= LINE_MAX) {             /* keep scanning for HM-10 status; ERR at '\n' */
        line_len = 0;
        line_overflowed = 1;
    }
    line[line_len++] = (char)c;
    line[line_len] = '\0';

    /* HM-10 status messages have no line ending (needs AT+NOTI1) */
    if (line_ends_with("OK+CONN") || line_ends_with("OK+SET:1")) {
        clear_line();
    } else if (line_ends_with("OK+LOST")) {
        clear_line();
        do_logout();
    }
}

void bt_init(void)
{
    TRISCbits.TRISC6 = 1;       /* EUSART requires both set */
    TRISCbits.TRISC7 = 1;
    TXSTAbits.SYNC = 0;
    BAUDCONbits.BRG16 = 1;
    TXSTAbits.BRGH = 1;
    SPBRGH = 0;
    SPBRG = SPBRG_9600;
    RCSTAbits.SPEN = 1;
    TXSTAbits.TXEN = 1;
    RCSTAbits.CREN = 1;
    PIE1bits.TXIE = 0;          /* TX is polled */
    PIE1bits.RCIE = 1;          /* RCIP is set in isr.c */

    rx_head = 0;
    rx_tail = 0;
    tx_head = 0;
    tx_tail = 0;
    clear_line();

    account_init();

    __delay_ms(HM10_BOOT_MS);
    bt_send("AT+NOTI1");        /* enables OK+CONN / OK+LOST */
}

void bt_rx_isr(void)
{
    unsigned char c, next;

    if (RCSTAbits.OERR) {
        RCSTAbits.CREN = 0;
        RCSTAbits.CREN = 1;
    }
    c = RCREG;                  /* clears RCIF */
    next = (rx_head + 1) & (RX_SIZE - 1);
    if (next != rx_tail) {
        rx_ring[rx_head] = c;
        rx_head = next;
    }
}

void bt_task(void)
{
    unsigned char c;

    while (rx_tail != rx_head && !buy_event) {
        c = rx_ring[rx_tail];
        rx_tail = (rx_tail + 1) & (RX_SIZE - 1);
        handle_rx_byte(c);
    }

    /* one byte per call: TXIF updates a cycle after writing TXREG */
    if (PIR1bits.TXIF && tx_tail != tx_head) {
        TXREG = tx_ring[tx_tail];
        tx_tail = (tx_tail + 1) & (TX_SIZE - 1);
    }
}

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
