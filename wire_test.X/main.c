/*
 * wire_test - 接線測試（PIC18F4520，內部 8 MHz），偵測漏接和鬆脫
 * 腳位跟 vending_machine.X 完全一樣，燒進去就能測，不用改線。
 *
 * 自動偵測（11 條）：RB0、RB2~RB5、RA4、RD0~RD4
 *   每支腳輪流測，約 15 ms 測完一輪：
 *     1. 讀現在的電位 v
 *     2. 輸出相反的電位幾微秒，再放開變回輸入
 *     3. 等 30 us 再讀：有接線 -> 被模組拉回 v；漏接 -> 停在相反的電位
 *   LCD 的 D4~D7、RS 靠 LCD 內部的上拉電阻，所以固定先拉低，看會不會回到高。
 *   斷過又接回來會記成 LOOSE 和次數，所以晃線就能找出鬆脫。
 *
 * 藍牙 RC6、RC7：大約每 3 秒送一次 AT，HM-10 回 OK 代表兩條都通。
 *   手機連線中不會回 OK，所以也會顯示 BT no reply。
 *   RC7 不用上面的方法測：實測線有接好也會顯示 OPEN。
 *
 * PIC 測不到、要用眼睛看的：
 *   RD5（LCD E）  ：右上角的 * 要一直閃；不閃或沒有字就是 E 或 LCD 電源有問題
 *   RC0~RC3、RA0~RA3（馬達）：按商品鍵 n，先動前擋門 n，再動後擋門 n
 *
 * 操作：
 *   商品鍵 1~4 ：測該貨道的 2 顆馬達，按住不放會一直重複（方便晃線）
 *   確認鍵     ：清除鬆脫紀錄，重測藍牙
 * 第 2 行 Try 後面是還沒測到的按鈕和投幣，測過的變成 -
 * 手機連上 HM-10 也會每 3 秒收到一次文字報告（LCD 壞掉時用）。
 */
#pragma config OSC = INTIO67, FCMEN = OFF, IESO = OFF
#pragma config PWRT = ON, BOREN = SBORDIS, BORV = 3
#pragma config WDT = OFF, MCLRE = OFF, LVP = OFF, XINST = OFF
#pragma config PBADEN = OFF, CCP2MX = PORTC, STVREN = ON

#include <xc.h>
#include <stdio.h>
#define _XTAL_FREQ 8000000UL

#define PAGE_MS     1500u       /* LCD 每頁顯示多久 */
#define MOVE_MS     600u        /* 馬達每個位置停多久 */

/* ---------------- 自動偵測的腳位 ---------------- */

#define PIN_COUNT   11
#define INPUT_COUNT 6           /* 編號 0~5 是投幣和按鈕 */
#define PIN_OK_KEY  5
#define PIN_LCD     6           /* 編號 6 以後都是 LCD */

typedef struct {
    volatile unsigned char *port, *lat, *tris;
    unsigned char mask;
    const char *name;           /* LCD 放得下：最多 9 個字 */
} pin_t;

static const pin_t pins[PIN_COUNT] = {
    {&PORTB, &LATB, &TRISB, 0x01, "RB0 COIN"},
    {&PORTB, &LATB, &TRISB, 0x04, "RB2 KEY1"},
    {&PORTB, &LATB, &TRISB, 0x08, "RB3 KEY2"},
    {&PORTB, &LATB, &TRISB, 0x10, "RB4 KEY3"},
    {&PORTB, &LATB, &TRISB, 0x20, "RB5 KEY4"},
    {&PORTA, &LATA, &TRISA, 0x10, "RA4 OK"},
    {&PORTD, &LATD, &TRISD, 0x01, "RD0 D4"},
    {&PORTD, &LATD, &TRISD, 0x02, "RD1 D5"},
    {&PORTD, &LATD, &TRISD, 0x04, "RD2 D6"},
    {&PORTD, &LATD, &TRISD, 0x08, "RD3 D7"},
    {&PORTD, &LATD, &TRISD, 0x10, "RD4 RS"},
};

static unsigned char is_open[PIN_COUNT];        /* 1 = 現在沒接到 */
static unsigned int  open_count[PIN_COUNT];     /* 從接到變成沒接到的次數 */
static unsigned char level[INPUT_COUNT];        /* 上次讀到：1 = 按下／擋住 */
static unsigned char same[INPUT_COUNT];         /* 連續讀到一樣的次數（防彈跳） */
static unsigned char seen_idle[INPUT_COUNT];
static unsigned char seen_active[INPUT_COUNT];
static unsigned char held[INPUT_COUNT];         /* 防彈跳後是否按著 */
static unsigned char key_event = 0;             /* 新按下的按鈕編號 1~5，0 = 沒有 */
static unsigned char bt_ok = 0;
static unsigned char lcd_dirty = 0;             /* LCD 的線斷過，要重新初始化 */
static unsigned char next_pin = 0;

/* ---------------- 伺服馬達（跟 vending_machine.X/servo.c 一樣的時槽 PWM） ---------------- */

/* 前 4 個前擋門，後 4 個後擋門。REST_US 是平常位置，跟 vending_machine.X/servo.c 一樣；
 * MOVE_US 的後擋門一律 2000，跟 servo.c 的後擋門 CLOSED（1500、1500、2000、2000）不完全相同，
 * 這裡只要看得出馬達有動、接線正常即可 */
static const unsigned int REST_US[8] = {2400, 2400, 2400, 2400,  500,  500,  500,  500};
static const unsigned int MOVE_US[8] = {1000, 1000, 1000, 1000, 2000, 2000, 2000, 2000};

static volatile unsigned int pulse_us[8];       /* 0 = 不送訊號 */
static volatile unsigned char cur_slot = 0;
static volatile unsigned char pin_high = 0;

/* 設定 Timer1 在 us 微秒後中斷（每 tick 0.5 us） */
static void tmr1_load(unsigned int us)
{
    unsigned int v = 0u - us * 2u;
    TMR1H = (unsigned char)(v >> 8);
    TMR1L = (unsigned char)v;
}

/* Timer1 中斷：20 ms 分成 8 個 2.5 ms 時槽輪流送脈波；脈寬 0 的馬達不送訊號 */
void __interrupt() isr(void)
{
    if (PIR1bits.TMR1IF) {
        unsigned int p = pulse_us[cur_slot];
        unsigned char m = (unsigned char)(1u << (cur_slot & 3));
        PIR1bits.TMR1IF = 0;

        if (pin_high == 0 && p != 0) {          /* 拉高，過 p 微秒再進來 */
            if (cur_slot < 4) LATC |= m; else LATA |= m;
            tmr1_load(p);
            pin_high = 1;
        } else {                                /* 拉低，等時槽剩下的時間 */
            if (cur_slot < 4) LATC &= (unsigned char)~m;
            else              LATA &= (unsigned char)~m;
            tmr1_load(pin_high ? 2500u - p : 2500u);
            pin_high = 0;
            cur_slot = (cur_slot + 1) & 7;
        }
    }
}

/* 設定馬達 0~7 的脈寬，0 = 停止送訊號；關中斷避免 ISR 讀到寫一半的值 */
static void servo_set(unsigned char motor, unsigned int us)
{
    INTCONbits.GIE = 0;
    pulse_us[motor] = us;
    INTCONbits.GIE = 1;
}

/* ---------------- 接線偵測 ---------------- */

/* 測一次。有接到回傳 1，並把原本的電位放到 *value */
static unsigned char probe_once(unsigned char i, unsigned char *value)
{
    volatile unsigned char *port = pins[i].port;
    volatile unsigned char *lat  = pins[i].lat;
    volatile unsigned char *tris = pins[i].tris;
    unsigned char m = pins[i].mask;
    unsigned char n = (unsigned char)~m;
    unsigned char v, after;

    if (i >= PIN_LCD) v = 1;                    /* LCD：內部上拉，應該回到高 */
    else v = (*port & m) ? 1 : 0;

    /* 關中斷：馬達中斷也會改 LATA；也確保只推幾微秒，
     * 按鈕按著時模組會跟我們互推，時間要短 */
    INTCONbits.GIE = 0;
    if (v) *lat &= n; else *lat |= m;
    *tris &= n;
    *tris |= m;
    INTCONbits.GIE = 1;

    __delay_us(30);
    after = (*port & m) ? 1 : 0;

    if (i >= PIN_LCD) {                         /* LCD 腳平常是輸出 0 */
        *tris &= n;
    }
    *value = v;
    return after == v;
}

/* 測下一支腳，更新狀態 */
static void monitor_step(void)
{
    unsigned char i = next_pin;
    unsigned char v = 0, ok = 0, tries;

    next_pin++;
    if (next_pin == PIN_COUNT) next_pin = 0;

    /* 連續 3 次都沒接到才算，避免剛好碰到訊號變化 */
    for (tries = 0; tries < 3 && !ok; tries++) ok = probe_once(i, &v);

    if (!ok) {
        if (!is_open[i]) {
            is_open[i] = 1;
            if (open_count[i] < 999) open_count[i]++;
        }
        if (i >= PIN_LCD) lcd_dirty = 1;
        if (i < INPUT_COUNT) {
            same[i] = 0;
            held[i] = 0;
        }
        return;
    }
    is_open[i] = 0;

    if (i < INPUT_COUNT) {
        if (i == 0) v = !v;                     /* 投幣模組擋到時輸出低電位 */
        if (v != level[i]) {
            level[i] = v;
            same[i] = 0;
        } else if (same[i] < 3) {
            same[i]++;
        }
        if (same[i] == 3) {
            if (!v) {
                seen_idle[i] = 1;
            } else if (seen_idle[i]) {          /* 要先看過放開，才算真的按下 */
                seen_active[i] = 1;
                if (!held[i] && i != 0) key_event = i;
            }
            held[i] = v && seen_idle[i];
        }
    }
}

/* 等約 ms 毫秒，等待中持續偵測 */
static void run_ms(unsigned int ms)
{
    while (ms--) {
        monitor_step();
        __delay_ms(1);
    }
}

/* ---------------- LCD（跟 vending_machine.X/lcd.c 一樣的時序） ---------------- */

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
static void lcd_show(const char *l1, const char *l2)
{
    lcd_line(0, l1);
    lcd_line(1, l2);
}

/* 右上角閃爍的 *：不閃代表 LCD 沒收到資料 */
static void lcd_heartbeat(void)
{
    static unsigned char on = 0;
    on = !on;
    lcd_send(0, 0x8F);
    lcd_send(1, on ? '*' : ' ');
}

/* ---------------- 藍牙 ---------------- */

/* 9600 baud，跟 bt.c 一樣 */
static void uart_init(void)
{
    TRISCbits.TRISC6 = 1;       /* EUSART 規定兩支都設成輸入 */
    TRISCbits.TRISC7 = 1;
    BAUDCONbits.BRG16 = 1;
    TXSTAbits.BRGH = 1;
    SPBRGH = 0;
    SPBRG = 207;
    RCSTAbits.SPEN = 1;
    TXSTAbits.TXEN = 1;
    RCSTAbits.CREN = 1;
}

/* 送出字串（阻塞） */
static void uart_text(const char *s)
{
    while (*s) {
        while (!PIR1bits.TXIF) ;
        TXREG = (unsigned char)*s++;
        NOP();
    }
}

/* 等 HM-10 回 "OK"，最多約 100 ms */
static unsigned char uart_wait_ok(void)
{
    unsigned int t;
    unsigned char c, last = 0;
    for (t = 0; t < 1000; t++) {
        if (RCSTAbits.OERR) {
            RCSTAbits.CREN = 0;
            RCSTAbits.CREN = 1;
        }
        if (PIR1bits.RCIF) {
            c = RCREG;
            if (last == 'O' && c == 'K') return 1;
            last = c;
        }
        __delay_us(100);
    }
    return 0;
}

/* 送 AT 看 HM-10 有沒有回 OK，結果放在 bt_ok；同時測到 RC6、RC7 兩條線 */
static void bt_check(void)
{
    unsigned char c;

    run_ms(100);                                /* 跟前一段文字隔開，HM-10 才認得 AT */
    while (PIR1bits.RCIF) c = RCREG;            /* 丟掉之前收到的字 */
    uart_text("AT");
    bt_ok = uart_wait_ok();
    if (!bt_ok) {                               /* 有些相容模組要有換行才會回 */
        uart_text("\r\n");
        bt_ok = uart_wait_ok();
    }
}

/* 把所有問題送到手機 */
static void bt_report(void)
{
    char buf[32];
    unsigned char i, bad = 0;

    for (i = 0; i < PIN_COUNT; i++) {
        if (open_count[i] == 0) continue;
        bad = 1;
        sprintf(buf, "%s %s x%u\r\n", is_open[i] ? "OPEN" : "LOOSE",
                pins[i].name, open_count[i]);
        uart_text(buf);
    }
    if (!bad) uart_text("11 wires OK\r\n");
}

/* ---------------- 畫面與主程式 ---------------- */

/* 找 from 之後下一個有問題的項目；PIN_COUNT 代表藍牙沒回應，255 = 沒有了 */
static unsigned char next_fault(unsigned char from)
{
    while (from < PIN_COUNT) {
        if (open_count[from]) return from;
        from++;
    }
    if (from == PIN_COUNT && !bt_ok) return from;
    return 255;
}

/* 顯示一個問題：OPEN／LOOSE 加腳位名稱和次數，或藍牙沒回應 */
static void draw_fault(unsigned char i)
{
    char l1[24], l2[24];
    if (i == PIN_COUNT) {
        lcd_show("BT no reply", "RC6 RC7 or phone");
        return;
    }
    sprintf(l1, "%s %s", is_open[i] ? "OPEN" : "LOOSE", pins[i].name);
    sprintf(l2, "Count %u", open_count[i]);
    lcd_show(l1, l2);
}

/* 沒有問題時的畫面：第 2 行列出還沒測到的按鈕和投幣 */
static void draw_ok(void)
{
    static const char label[INPUT_COUNT + 1] = "C1234K";    /* C = 投幣，K = 確認鍵 */
    char l2[] = "Try ------";
    unsigned char i, left = 0;
    for (i = 0; i < INPUT_COUNT; i++) {
        if (!seen_active[i]) {
            l2[4 + i] = label[i];
            left = 1;
        }
    }
    lcd_show("Wires OK 11+BT", left ? l2 : "Inputs OK");
}

/* 動一顆馬達：平常位置 -> 出貨位置 -> 平常位置，然後停止送訊號 */
static void motor_test(unsigned char motor)
{
    char l1[24];
    sprintf(l1, "Motor %s%u", motor < 4 ? "RC" : "RA", motor & 3);
    lcd_show(l1, motor < 4 ? "Front gate" : "Rear gate");
    servo_set(motor, REST_US[motor]);
    run_ms(MOVE_MS);
    servo_set(motor, MOVE_US[motor]);
    run_ms(MOVE_MS);
    servo_set(motor, REST_US[motor]);
    run_ms(MOVE_MS);
    servo_set(motor, 0);
}

/* 處理按鈕：確認鍵清除紀錄並重測藍牙，商品鍵測該貨道的 2 顆馬達 */
static void handle_key(void)
{
    unsigned char i, k = key_event;

    if (k == PIN_OK_KEY) {
        lcd_show("Clear, retest...", "");
        bt_check();
        for (i = 0; i < PIN_COUNT; i++) {
            is_open[i] = 0;                     /* 還沒接的馬上會再測到 */
            open_count[i] = 0;
        }
        run_ms(PIN_COUNT * 2);
    } else {
        do {
            motor_test(k - 1);
            motor_test(k + 3);
        } while (held[k]);
    }
    key_event = 0;                              /* 測試中按的不算 */
}

/* 主程式：初始化後一直輪流顯示問題或 OK，期間持續偵測接線，並定時測藍牙、回報手機 */
void main(void)
{
    unsigned char page = 0, f, t, pages = 0;

    OSCCON = 0x70;              /* 內部 8 MHz */
    ADCON1 = 0x0F;              /* 全部數位 I/O */
    CMCON  = 0x07;              /* 關閉比較器 */
    INTCON2bits.RBPU = 1;       /* 關閉 PORTB 內部上拉，不然測不出漏接 */

    LATA = 0x00;
    LATB = 0x00;
    LATC = 0x00;
    LATD = 0x00;
    TRISA = 0xF0;               /* RA0~RA3 馬達輸出 */
    TRISB = 0xFF;
    TRISC = 0xF0;               /* RC0~RC3 馬達 */
    TRISD = 0xC0;

    uart_init();

    T1CON = 0x80;
    tmr1_load(100);
    PIR1bits.TMR1IF = 0;
    PIE1bits.TMR1IE = 1;
    INTCONbits.PEIE = 1;
    INTCONbits.GIE = 1;
    T1CONbits.TMR1ON = 1;

    lcd_init();
    lcd_show("Wire test", "Checking...");
    __delay_ms(500);            /* 等 HM-10 開機 */
    bt_check();
    run_ms(200);

    while (1) {
        /* 每 8 頁也重新初始化一次：E 測不到，接回來後靠這個恢復畫面 */
        if (lcd_dirty || (pages & 7) == 7) {
            lcd_dirty = 0;
            lcd_init();
        }
        pages++;

        f = next_fault(page);               /* 有問題就輪流顯示，沒有才顯示 OK */
        if (f == 255) f = next_fault(0);
        if (f == 255) draw_ok();
        else draw_fault(f);
        page = (f == 255) ? 0 : f + 1;

        for (t = 0; t < PAGE_MS / 250u && key_event == 0; t++) {
            lcd_heartbeat();
            run_ms(250);
        }
        if (key_event) handle_key();
        else if (pages & 1) bt_report();
        else bt_check();                    /* 大約每 3 秒重測一次 */
    }
}
