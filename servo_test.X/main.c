/*
 * servo_test - 雙擋門出貨模擬（PIC18F4520，內部 8 MHz）
 *
 * 每條貨道 2 顆馬達：
 *   貨道     前擋門（下面）   後擋門（上面）
 *    1         RC0             RA0
 *    2         RC1             RA1
 *    3         RC2             RA2
 *    4         RC3             RA3
 * 馬達電源：5V 獨立供電，GND 要跟 PIC 共地
 *
 * 獨立的測試程式，跟 vending_machine.X 不共用任何程式碼，用來在板子上調擋門角度和時間。
 *
 * 這裡的出貨過程（後擋門平常放行，商品排在前擋門前）：
 *   1. 後擋門擋住，等 SERVO_REAR_MS    （擋住第 2 個商品）
 *   2. 前擋門放行，等 SERVO_OPEN_MS    （第 1 個商品滑出）
 *   3. 前擋門擋住，等 SERVO_CLOSE_MS
 *   4. 後擋門放行，等 SERVO_RELEASE_MS （第 2 個商品滑到前擋門前）
 *
 * 注意：這是較早的版本，跟主程式已經不同，以主程式為準。
 *   主程式（vending_machine.X/servo.c）的順序是
 *   「前擋門開 -> 前擋門關 -> 後擋門關 -> 後擋門開」，
 *   後擋門的脈寬和每一步的等待時間也不一樣。
 *
 * 使用方式：只改下面「可調整參數」，重新燒錄，看擋門動作。
 * 調好的數字要手動抄到 vending_machine.X 的 servo.c（脈寬）和 servo.h（時間）。
 * 這個程式用 __delay_ms() 阻塞等待，只有一個中斷優先權，跟主程式的寫法不同。
 */
#pragma config OSC = INTIO67, FCMEN = OFF, IESO = OFF
#pragma config PWRT = ON, BOREN = SBORDIS, BORV = 3
#pragma config WDT = OFF, MCLRE = ON, LVP = OFF, XINST = OFF
#pragma config PBADEN = OFF, CCP2MX = PORTC, STVREN = ON

#include <xc.h>
#define _XTAL_FREQ 8000000UL

/* ======================= 可調整參數 ======================= */

/* 模式
 *   1 = 自動出貨：選定的貨道照出貨過程跑一次 -> 休息 -> 一直重複
 *   2 = 置中：8 顆馬達都停在 CENTER_US，用來安裝舵角和擋門
 *   3 = 待機位置：前擋門擋住、後擋門放行，不動，用來放商品、看排得好不好
 */
#define MODE        1

/* 要測哪個貨道：0 = 4 個輪流，1~4 = 只測那一個 */
#define TEST_SLOT   0

#define SERVO_MIN_US    500     /* 脈寬下限，約 0 度 */
#define SERVO_MAX_US    2400    /* 脈寬上限，約 180 度 */

/* 每顆馬達的擋住、放行脈寬（微秒），範圍 SERVO_MIN_US~SERVO_MAX_US
 * 前 4 個 = 前擋門（貨道 1~4），後 4 個 = 後擋門（貨道 1~4）
 * 大約每 1 度 = 10 微秒；500 約 0 度，1450 約 90 度，2400 約 180 度 */
const unsigned int SERVO_CLOSED_US[8] = {2400, 2400, 2400, 2400,  500,  500,  500,  500};
const unsigned int SERVO_OPEN_US[8]   = {1000, 1000, 1000, 1000, 2000, 2000, 2000, 2000};

#define SERVO_REAR_MS       300     /* 後擋門擋住後，等它到位 */
#define SERVO_OPEN_MS       500     /* 前擋門打開，讓第 1 個商品滑出 */
#define SERVO_CLOSE_MS      300     /* 前擋門關上 */
#define SERVO_RELEASE_MS    500     /* 後擋門打開，讓下一個商品滑到前擋門 */

#define REST_MS         3000    /* 出貨完休息多久再測下一次 */
#define CENTER_US       1450    /* 模式 2 用的置中位置（約 90 度） */

/* ========================================================== */

volatile unsigned int pulse_us[8];      /* 8 顆馬達目前的脈寬 */
volatile unsigned char cur_slot = 0;    /* 現在輪到第幾顆 */
volatile unsigned char pin_high = 0;    /* 腳位目前是高還是低 */

/* 設定 Timer1 在 us 微秒後中斷（每數一下 0.5 微秒，所以數 us*2 下） */
void tmr1_load(unsigned int us)
{
    unsigned int v = 0 - us * 2;        /* 16 位元下等於 65536 - us*2 */
    TMR1H = (unsigned char)(v >> 8);    /* 先寫高位元組 */
    TMR1L = (unsigned char)v;
}

/* Timer1 中斷：20 ms 分成 8 段，每段 2.5 ms 服務一顆馬達 */
void __interrupt() isr(void)
{
    if (PIR1bits.TMR1IF) {
        unsigned int p = pulse_us[cur_slot];
        PIR1bits.TMR1IF = 0;

        if (pin_high == 0) {
            /* 拉高這顆的腳，過 p 微秒再進來 */
            if (cur_slot == 0) LATCbits.LATC0 = 1;
            if (cur_slot == 1) LATCbits.LATC1 = 1;
            if (cur_slot == 2) LATCbits.LATC2 = 1;
            if (cur_slot == 3) LATCbits.LATC3 = 1;
            if (cur_slot == 4) LATAbits.LATA0 = 1;
            if (cur_slot == 5) LATAbits.LATA1 = 1;
            if (cur_slot == 6) LATAbits.LATA2 = 1;
            if (cur_slot == 7) LATAbits.LATA3 = 1;
            tmr1_load(p);
            pin_high = 1;
        } else {
            /* 拉低這顆的腳，等這 2.5 ms 剩下的時間，換下一顆 */
            if (cur_slot == 0) LATCbits.LATC0 = 0;
            if (cur_slot == 1) LATCbits.LATC1 = 0;
            if (cur_slot == 2) LATCbits.LATC2 = 0;
            if (cur_slot == 3) LATCbits.LATC3 = 0;
            if (cur_slot == 4) LATAbits.LATA0 = 0;
            if (cur_slot == 5) LATAbits.LATA1 = 0;
            if (cur_slot == 6) LATAbits.LATA2 = 0;
            if (cur_slot == 7) LATAbits.LATA3 = 0;
            tmr1_load(2500 - p);
            pin_high = 0;
            cur_slot++;
            if (cur_slot == 8) cur_slot = 0;
        }
    }
}

/* 改某顆馬達（0~7）的脈寬（超出 500~2400 會被限制） */
void servo_set(unsigned char motor, unsigned int us)
{
    if (us < SERVO_MIN_US) us = SERVO_MIN_US;
    if (us > SERVO_MAX_US) us = SERVO_MAX_US;
    INTCONbits.GIE = 0;         /* 16 位元要寫兩次，不能被中斷讀到一半 */
    pulse_us[motor] = us;
    INTCONbits.GIE = 1;
}

/* 一個貨道（0~3）出貨一次（順序跟主程式不同，見檔案開頭），阻塞直到做完並休息 REST_MS */
void dispense(unsigned char slot)
{
    servo_set(slot + 4, SERVO_CLOSED_US[slot + 4]);     /* 1. 後擋門擋住 */
    __delay_ms(SERVO_REAR_MS);
    servo_set(slot, SERVO_OPEN_US[slot]);               /* 2. 前擋門放行 */
    __delay_ms(SERVO_OPEN_MS);
    servo_set(slot, SERVO_CLOSED_US[slot]);             /* 3. 前擋門擋住 */
    __delay_ms(SERVO_CLOSE_MS);
    servo_set(slot + 4, SERVO_OPEN_US[slot + 4]);       /* 4. 後擋門放行 */
    __delay_ms(SERVO_RELEASE_MS);
    __delay_ms(REST_MS);                                /* 休息，方便看下一次 */
}

/* main()：設定腳位和 Timer1，擋門放到開機位置，再依 MODE 重複出貨或維持不動 */
void main(void)
{
    unsigned char i;

    OSCCON = 0x70;              /* 內部 8 MHz */
    ADCON1 = 0x0F;              /* 全部數位 I/O（RA0~RA3 原本是類比腳） */
    CMCON  = 0x07;              /* 關閉比較器（也用到 RA0~RA3） */

    /* RC0~RC3、RA0~RA3 設成輸出，先輸出 0 */
    LATC  &= 0xF0;
    TRISC &= 0xF0;
    LATA  &= 0xF0;
    TRISA &= 0xF0;

    /* 開機位置：前擋門擋住、後擋門放行（模式 2 則全部置中） */
    for (i = 0; i < 4; i++) {
        if (MODE == 2) {
            pulse_us[i]     = CENTER_US;
            pulse_us[i + 4] = CENTER_US;
        } else {
            pulse_us[i]     = SERVO_CLOSED_US[i];
            pulse_us[i + 4] = SERVO_OPEN_US[i + 4];
        }
    }

    /* Timer1：預除 1:1，每數一下 0.5 微秒 */
    T1CON = 0x80;
    tmr1_load(100);
    PIR1bits.TMR1IF = 0;
    PIE1bits.TMR1IE = 1;
    INTCONbits.PEIE = 1;
    INTCONbits.GIE = 1;
    T1CONbits.TMR1ON = 1;

    __delay_ms(1000);           /* 開機等馬達轉到位 */

    while (1) {
        if (MODE != 1) continue;            /* 模式 2、3：什麼都不做，維持角度 */

        if (TEST_SLOT == 0) {
            for (i = 0; i < 4; i++) dispense(i);
        } else {
            dispense((unsigned char)(TEST_SLOT - 1));
        }
    }
}
