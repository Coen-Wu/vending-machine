/*
 * servo_test - （PIC18F4520，內部 8 MHz）
 *
 * 馬達訊號線：貨道 1~4 = RC0、RC1、RC2、RC3
 * 馬達電源：5V 獨立供電，GND 要跟 PIC 共地
 *
 * 使用方式：只改下面「可調整參數」，重新燒錄，看擋桿動作。
 */
#pragma config OSC = INTIO67, FCMEN = OFF, IESO = OFF
#pragma config PWRT = ON, BOREN = SBORDIS, BORV = 3
#pragma config WDT = OFF, MCLRE = ON, LVP = OFF, XINST = OFF
#pragma config PBADEN = OFF, CCP2MX = PORTC, STVREN = ON

#include <xc.h>
#define _XTAL_FREQ 8000000UL

/* ======================= 可調整參數 ======================= */

/* 模式
 *   1 = 自動出貨：選定的貨道輪流 開門 -> 停留 -> 關門 -> 休息，一直重複
 *   2 = 置中：4 顆馬達都停在 CENTER_US，用來安裝舵角和擋桿
 */
#define MODE        1

/* 要測哪個貨道：0 = 4 個輪流，1~4 = 只測那一個 */
#define TEST_SLOT   0

#define SERVO_MIN_US    500     /* 脈寬下限，約 0 度 */
#define SERVO_MAX_US    2400    /* 脈寬上限，約 180 度 */

/* 每個貨道的關門、開門脈寬（微秒），範圍 SERVO_MIN_US~SERVO_MAX_US
 * 大約每 1 度 = 10 微秒；500 約 0 度，1450 約 90 度，2400 約 180 度 */
const unsigned int SERVO_CLOSED_US[4] = {1000, 1000, 1000, 1000};
const unsigned int SERVO_OPEN_US[4]   = {1500, 1500, 1500, 1500};

#define SERVO_HOLD_MS   300     /* 開門停留時間：太長會掉兩個 */
#define REST_MS         2000    /* 關門後休息多久再測下一次 */
#define CENTER_US       1450    /* 模式 2 用的置中位置（約 90 度） */

/* ========================================================== */

volatile unsigned int pulse_us[4];      /* 4 顆馬達目前的脈寬 */
volatile unsigned char cur_slot = 0;    /* 現在輪到第幾顆 */
volatile unsigned char pin_high = 0;    /* 腳位目前是高還是低 */

/* 設定 Timer1 在 us 微秒後中斷（每數一下 0.5 微秒，所以數 us*2 下） */
void tmr1_load(unsigned int us)
{
    unsigned int v = 0 - us * 2;        /* 16 位元下等於 65536 - us*2 */
    TMR1H = (unsigned char)(v >> 8);    /* 先寫高位元組 */
    TMR1L = (unsigned char)v;
}

/* Timer1 中斷：20 ms 分成 4 段，每段 5 ms 服務一顆馬達 */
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
            tmr1_load(p);
            pin_high = 1;
        } else {
            /* 拉低這顆的腳，等這 5 ms 剩下的時間，換下一顆 */
            if (cur_slot == 0) LATCbits.LATC0 = 0;
            if (cur_slot == 1) LATCbits.LATC1 = 0;
            if (cur_slot == 2) LATCbits.LATC2 = 0;
            if (cur_slot == 3) LATCbits.LATC3 = 0;
            tmr1_load(5000 - p);
            pin_high = 0;
            cur_slot++;
            if (cur_slot == 4) cur_slot = 0;
        }
    }
}

/* 改某顆馬達的脈寬（超出 500~2400 會被限制） */
void servo_set(unsigned char slot, unsigned int us)
{
    if (us < SERVO_MIN_US) us = SERVO_MIN_US;
    if (us > SERVO_MAX_US) us = SERVO_MAX_US;
    INTCONbits.GIE = 0;         /* 16 位元要寫兩次，不能被中斷讀到一半 */
    pulse_us[slot] = us;
    INTCONbits.GIE = 1;
}

/* 一個貨道出貨一次：開門 -> 停留 -> 關門 -> 休息 */
void dispense(unsigned char slot)
{
    servo_set(slot, SERVO_OPEN_US[slot]);
    __delay_ms(SERVO_HOLD_MS);
    servo_set(slot, SERVO_CLOSED_US[slot]);
    __delay_ms(REST_MS);
}

void main(void)
{
    unsigned char i;

    OSCCON = 0x70;              /* 內部 8 MHz */
    ADCON1 = 0x0F;              /* 全部數位 I/O */

    /* RC0~RC3 設成輸出，先輸出 0 */
    LATC  &= 0xF0;
    TRISC &= 0xF0;

    /* 開機先全部關門（模式 2 則全部置中） */
    for (i = 0; i < 4; i++) {
        if (MODE == 2) pulse_us[i] = CENTER_US;
        else           pulse_us[i] = SERVO_CLOSED_US[i];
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
        if (MODE == 2) continue;            /* 置中模式：什麼都不做，維持角度 */

        if (TEST_SLOT == 0) {
            for (i = 0; i < 4; i++) dispense(i);
        } else {
            dispense((unsigned char)(TEST_SLOT - 1));
        }
    }
}
