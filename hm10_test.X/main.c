/*
 * hm10_test - HM-10 藍牙模組測試（PIC18F4520，內部 8 MHz）
 *
 * 用販賣機原本的接線，不用拆線：PIC 送 AT 指令給 HM-10，回覆顯示在 LCD。
 * 測完後把 vending_machine.X 燒回去。HM-10 的設定存在模組裡，換程式不會消失。
 *
 * 接線（跟 vending_machine.X 相同）
 *   HM-10：RC6 -> RXD，RC7 <- TXD，9600 8N1
 *   LCD  ：RD0~RD3 -> D4~D7，RD4 -> RS，RD5 -> E，RW 接 GND
 *   按鈕 ：RB2~RB5 = 1~4，RA4 = 確認鍵（5）
 *
 * 按鈕（每次等 LCD 顯示結果後再按下一個）
 *   1    查詢：每按一次送下一個查詢指令（queries[]）
 *   2    設成販賣機的 beacon：寫入 settings[] 的名稱和 ID、開啟 iBeacon、AT+RESET，
 *        再逐項讀回來比對。全部正確顯示「Beacon ready」，
 *        否則停在第一個不對的項目，顯示「NG 指令」和模組的回覆
 *   3    關閉 iBeacon：AT+IBEA0、AT+RESET，再查 AT+IBEA? 確認。名稱和 ID 會留著
 *   4    送 AT：手機連線中時，看 HM-10 會不會中斷連線
 *   確認 回覆超過 16 個字時，看下一段
 *
 * 開機時先試指令不加結尾，沒回應再試加 CR LF，LCD 會顯示哪一種有回應。
 * vending_machine.X 的 bt.c 送 AT+NOTI1 沒有加結尾，所以只有 CR LF 有回應的話，bt.c 要改。
 *
 * 手機連線時 HM-10 會把 AT+ 指令當成資料傳給手機，所以按鈕 1~3 不會送出。
 * 手機送來的販賣機指令一律回 ERR（不登入、不扣款），LCD 只顯示指令名稱，不顯示 PIN。
 *
 * 開機時請不要按著按鈕：程式記下放開時的電位，之後不同就算按下，
 * 所以按鈕模組是高電位或低電位觸發都可以用。
 */
#pragma config OSC = INTIO67, FCMEN = OFF, IESO = OFF
#pragma config PWRT = ON, BOREN = SBORDIS, BORV = 3
#pragma config WDT = OFF, MCLRE = OFF, LVP = OFF, XINST = OFF
#pragma config PBADEN = OFF, CCP2MX = PORTC, STVREN = ON

#include <xc.h>
#include <string.h>
#define _XTAL_FREQ 8000000UL

#define SPBRG_9600      207     /* 8 MHz / (4 * 208) = 9615 baud */

#define BOOT_MS         1000    /* 等 HM-10 開機 */
#define REPLY_MS        1000    /* 最多等多久才開始有回覆 */
#define QUIET_MS        100     /* 這麼久沒有新資料，就當作收完了 */
#define RESET_MS        2000    /* AT+RESET 後等模組重新開機 */
#define SHOW_MS         1500    /* 連續送多個指令時，每個結果停留多久 */

#define RX_SIZE         128     /* 收到的文字上限，含結尾的 0 */

/* 按鈕 1 依序查詢的指令 */
static const char * const queries[] = {
    "AT+VERR?", "AT+VERS?", "AT+IBEA?", "AT+NAME?",
    "AT+MARJ?", "AT+MINO?", "AT+IBE0?", "AT+IBE1?",
    "AT+IBE2?", "AT+IBE3?", "AT+ADTY?", "AT+NOTI?"
};
#define QUERY_COUNT     (sizeof(queries) / sizeof(queries[0]))

/*
 * 按鈕 2 寫入的設定，要和 iOS app 一致：
 *   UUID 3C9E53E4-B939-4C38-B038-76107808290A，major 1，minor 7，名稱 VM-07
 * UUID 分成 4 段，每段 8 個十六進位字。需要 HM-10 韌體 V520 以上（AT+IBE0~3）。
 */
typedef struct {
    const char *set;            /* 寫入的指令 */
    const char *query;          /* 讀回來的指令 */
    const char *expect;         /* 讀回來的回覆裡要有這段文字 */
} setting_t;

static const setting_t settings[] = {
    {"AT+IBEA1",        "AT+IBEA?", ":1"},
    {"AT+NAMEVM-07",    "AT+NAME?", "VM-07"},
    {"AT+MARJ0x0001",   "AT+MARJ?", "0001"},
    {"AT+MINO0x0007",   "AT+MINO?", "0007"},
    {"AT+IBE03C9E53E4", "AT+IBE0?", "3C9E53E4"},
    {"AT+IBE1B9394C38", "AT+IBE1?", "B9394C38"},
    {"AT+IBE2B0387610", "AT+IBE2?", "B0387610"},
    {"AT+IBE37808290A", "AT+IBE3?", "7808290A"}
};
#define SETTING_COUNT   (sizeof(settings) / sizeof(settings[0]))

/* 中斷把收到的字放進 rx，主程式用 rx_clear() 清空 */
static volatile char rx[RX_SIZE];
static volatile unsigned char rx_len;

static char text[RX_SIZE];          /* 最近一次收到的文字 */
static unsigned char page;          /* LCD 第 2 行從第幾段開始顯示 */
static const char *title = "";      /* LCD 第 1 行 */

static unsigned char use_crlf;      /* 1 = 指令要加 CR LF */
static unsigned char connected;     /* 1 = 手機連線中 */
static unsigned char idle_keys;     /* 沒按按鈕時的電位 */

/* ------------------------- LCD（同 vending_machine.X/lcd.c） ------------------------- */

/* 送 4 位元到 RD0~RD3，E 拉高再拉低 */
static void lcd_write4(unsigned char n)
{
    LATD = (LATD & 0xF0) | (n & 0x0F);
    LATDbits.LATD5 = 1;
    __delay_us(1);
    LATDbits.LATD5 = 0;
}

/* 送一個位元組：rs = 0 指令，rs = 1 字元 */
static void lcd_send(unsigned char rs, unsigned char b)
{
    LATDbits.LATD4 = rs;
    lcd_write4(b >> 4);
    lcd_write4(b);
    __delay_us(50);
}

/* LCD 開機初始化：切成 4-bit、2 行、開顯示 */
static void lcd_init(void)
{
    LATD  &= 0xC0;
    TRISD &= 0xC0;
    __delay_ms(40);
    lcd_write4(0x3); __delay_ms(5);
    lcd_write4(0x3); __delay_us(150);
    lcd_write4(0x3); __delay_us(150);
    lcd_write4(0x2); __delay_us(150);
    lcd_send(0, 0x28);
    lcd_send(0, 0x0C);
    lcd_send(0, 0x06);
    lcd_send(0, 0x01);
    __delay_ms(2);
}

/* 在第 row 行寫 s，不足 16 格補空白 */
static void lcd_line(unsigned char row, const char *s)
{
    unsigned char i;
    lcd_send(0, row == 0 ? 0x80 : 0xC0);
    for (i = 0; i < 16; i++) {
        if (*s) lcd_send(1, (unsigned char)*s++);
        else    lcd_send(1, ' ');
    }
}

/* 顯示兩行字，蓋掉舊畫面 */
static void lcd_show(const char *line1, const char *line2)
{
    lcd_line(0, line1);
    lcd_line(1, line2);
}

/* ------------------------- UART ------------------------- */

/* UART 接收中斷：把收到的字放進 rx[]，滿了就丟掉 */
void __interrupt() isr(void)
{
    if (PIR1bits.RCIF) {
        char c;
        if (RCSTAbits.OERR) {           /* 溢位後要重開接收才會繼續收 */
            RCSTAbits.CREN = 0;
            RCSTAbits.CREN = 1;
        }
        c = (char)RCREG;                /* 讀了就清掉 RCIF */
        if (c != 0 && rx_len < RX_SIZE - 1) {
            rx[rx_len] = c;
            rx_len++;
        }
    }
}

/* EUSART 設成 9600 8N1，開接收中斷（跟 bt.c 相同設定） */
static void uart_init(void)
{
    TRISCbits.TRISC6 = 1;               /* EUSART 規定兩支腳都設 1 */
    TRISCbits.TRISC7 = 1;
    TXSTAbits.SYNC = 0;
    BAUDCONbits.BRG16 = 1;
    TXSTAbits.BRGH = 1;
    SPBRGH = 0;
    SPBRG = SPBRG_9600;
    RCSTAbits.SPEN = 1;
    TXSTAbits.TXEN = 1;
    RCSTAbits.CREN = 1;
    PIE1bits.RCIE = 1;
    INTCONbits.PEIE = 1;
    INTCONbits.GIE = 1;
}

/* 送出字串，等每個字送進 TXREG（阻塞） */
static void uart_send(const char *s)
{
    while (*s) {
        while (!PIR1bits.TXIF) { }
        TXREG = (unsigned char)*s++;
        __delay_us(2);                  /* 寫入 TXREG 後，TXIF 慢一個週期才更新 */
    }
}

/* 清空接收緩衝區；暫關接收中斷，避免同時被 ISR 改到 */
static void rx_clear(void)
{
    PIE1bits.RCIE = 0;
    rx_len = 0;
    PIE1bits.RCIE = 1;
}

/* 等資料停下來 QUIET_MS，再搬到 text[]；first_ms 內都沒資料就放棄。回傳收到幾個字 */
static unsigned char rx_collect(unsigned int first_ms)
{
    unsigned char seen = 0, quiet = 0, i;

    while (rx_len == 0) {
        if (first_ms == 0) {
            text[0] = '\0';
            return 0;
        }
        first_ms--;
        __delay_ms(1);
    }
    while (quiet < QUIET_MS) {
        __delay_ms(1);
        quiet++;
        if (rx_len != seen) {
            seen = rx_len;
            quiet = 0;
        }
    }
    PIE1bits.RCIE = 0;
    seen = rx_len;
    for (i = 0; i < seen; i++) text[i] = rx[i];
    text[seen] = '\0';
    rx_len = 0;
    PIE1bits.RCIE = 1;
    return seen;
}

/* ------------------------- 顯示 ------------------------- */

/* 第 1 行 title，第 2 行 text 的第 page 段。換行等看不到的字改成空白，開頭的略過 */
static void show_text(void)
{
    char l2[17];
    unsigned char i, start = 0, len;

    for (i = 0; text[i]; i++) {
        if (text[i] < ' ' || text[i] > '~') text[i] = ' ';
    }
    while (text[start] == ' ') start++;
    len = (unsigned char)strlen(&text[start]);
    while (len > 0 && text[start + len - 1] == ' ') len--;
    text[start + len] = '\0';

    if ((unsigned int)page * 16u >= len) page = 0;      /* 看完最後一段，回到開頭 */
    strncpy(l2, &text[start + page * 16u], 16);
    l2[16] = '\0';
    lcd_show(title, len > 0 ? l2 : "No reply");
}

/* 從 HM-10 的訊息判斷手機有沒有連線。先看斷線，因為 DISCONNECTED 裡面也有 CONN */
static void update_connected(void)
{
    if (strstr(text, "LOST") || strstr(text, "DISC")) connected = 0;
    else if (strstr(text, "CONN")) connected = 1;
}

/* ------------------------- 指令 ------------------------- */

/* 送一個指令，結果顯示在 LCD。回傳收到幾個字 */
static unsigned char command(const char *cmd)
{
    unsigned char n;

    title = cmd;
    page = 0;
    lcd_show(title, "...");
    rx_clear();
    uart_send(cmd);
    if (use_crlf) uart_send("\r\n");
    n = rx_collect(REPLY_MS);
    update_connected();
    show_text();
    return n;
}

/* 找出指令要不要加 CR LF。都沒回應就回傳 0 */
static unsigned char detect_ending(void)
{
    use_crlf = 0;
    (void)command("AT");
    if (strstr(text, "OK")) return 1;

    /* 需要結尾的模組還留著剛才的 "AT"，先送 CR LF 清掉 */
    uart_send("\r\n");
    (void)rx_collect(REPLY_MS);

    use_crlf = 1;
    (void)command("AT");
    if (strstr(text, "OK")) return 1;

    use_crlf = 0;
    return 0;
}

/* 開機流程：找出指令結尾、打開連線通知，顯示按鈕說明 */
static void start(void)
{
    if (!detect_ending()) {
        lcd_show("HM-10 no reply", "Check wiring");
        return;
    }
    (void)command("AT+NOTI1");          /* 連線、斷線時才會送 OK+CONN、OK+LOST */
    __delay_ms(SHOW_MS);
    lcd_show(use_crlf ? "Ending: CR LF" : "Ending: none", "1?2on 3off 4AT");
}

/* 重新啟動模組，設定才會生效 */
static void reset_module(void)
{
    (void)command("AT+RESET");
    __delay_ms(RESET_MS);
}

/* 寫入 settings[]，重新啟動後逐項讀回來比對 */
static void beacon_on(void)
{
    static char ng[17];                 /* title 會一直指著它，所以用 static */
    unsigned char i;

    for (i = 0; i < SETTING_COUNT; i++) (void)command(settings[i].set);
    reset_module();
    for (i = 0; i < SETTING_COUNT; i++) {
        (void)command(settings[i].query);
        if (!strstr(text, settings[i].expect)) {
            strcpy(ng, "NG ");
            strcat(ng, settings[i].query);
            title = ng;
            show_text();
            return;
        }
    }
    title = "Beacon ready";
    strcpy(text, "VM-07 ID 1/7");
    show_text();
}

/* 關閉 iBeacon，重新啟動後讀回來確認 */
static void beacon_off(void)
{
    (void)command("AT+IBEA0");
    __delay_ms(SHOW_MS);
    reset_module();
    (void)command("AT+IBEA?");
}

/* ------------------------- 手機 ------------------------- */

/* 沒按按鈕時收到的資料：連線通知，或手機送來的指令 */
static void handle_incoming(void)
{
    static const char * const names[] = {"LOGIN", "LOGOUT", "REG", "BUY", "BAL"};
    unsigned char i;

    update_connected();
    page = 0;
    title = connected ? "Phone connected" : "HM-10 says";
    for (i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
        if (strstr(text, names[i])) {
            title = "From phone";
            strcpy(text, names[i]);     /* 只留指令名稱，不顯示帳號和 PIN */
            uart_send("ERR\r\n");
            break;
        }
    }
    show_text();
}

/* ------------------------- 按鈕 ------------------------- */

/* bit 0~4 = 按鈕 1~5 的電位 */
static unsigned char read_pins(void)
{
    unsigned char v = 0;
    if (PORTBbits.RB2) v |= 0x01;
    if (PORTBbits.RB3) v |= 0x02;
    if (PORTBbits.RB4) v |= 0x04;
    if (PORTBbits.RB5) v |= 0x08;
    if (PORTAbits.RA4) v |= 0x10;
    return v;
}

/* 回傳新按下的按鈕 1~5，沒有就回傳 0。每 1 ms 呼叫一次，連續 30 次相同才算數 */
static unsigned char read_button(void)
{
    static unsigned char last, count, stable;
    unsigned char now = read_pins() ^ idle_keys;
    unsigned char pressed, b;

    if (now != last) {
        last = now;
        count = 0;
        return 0;
    }
    if (count < 30) {
        count++;
        return 0;
    }
    pressed = now & (unsigned char)~stable;
    stable = now;
    for (b = 1; b <= 5; b++) {
        if (pressed & 0x01) return b;
        pressed >>= 1;
    }
    return 0;
}

/* 依按鈕執行對應的測試；手機連線中不送 AT+ 設定指令 */
static void handle_button(unsigned char b)
{
    static unsigned char next_query;

    if (b == 5) {
        page++;
        show_text();
    } else if (b == 4) {
        (void)command("AT");
        if (strstr(text, "OK")) connected = 0;  /* 模組有回應，表示沒有連線（或剛中斷） */
    } else if (connected) {
        lcd_show("Phone connected", "Disconnect first");
    } else if (b == 1) {
        (void)command(queries[next_query]);
        next_query++;
        if (next_query == QUERY_COUNT) next_query = 0;
    } else if (b == 2) {
        beacon_on();
    } else if (b == 3) {
        beacon_off();
    }
}

/* ------------------------- 主程式 ------------------------- */

/* 主程式：初始化 LCD、UART、按鈕後，每 1 ms 處理收到的資料和按鈕 */
void main(void)
{
    unsigned char b;

    OSCCON = 0x70;                      /* 內部 8 MHz */
    ADCON1 = 0x0F;                      /* 全部數位 I/O */
    CMCON  = 0x07;                      /* 關閉比較器 */

    /* 馬達訊號固定輸出 0：沒有脈波，馬達不會轉 */
    LATC  &= 0xF0;
    TRISC &= 0xF0;
    LATA  &= 0xF0;
    TRISA &= 0xF0;

    TRISB |= 0x3C;                      /* RB2~RB5 按鈕 */
    TRISAbits.TRISA4 = 1;

    lcd_init();
    lcd_show("HM-10 test", "Starting...");
    uart_init();
    __delay_ms(BOOT_MS);
    idle_keys = read_pins();
    start();

    while (1) {
        __delay_ms(1);
        if (rx_len > 0 && rx_collect(0) > 0) handle_incoming();
        b = read_button();
        if (b != 0) handle_button(b);
    }
}
