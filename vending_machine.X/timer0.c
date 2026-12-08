/*
 * timer0.c - Timer0 產生 1 ms 系統 tick
 * Fosc = 8 MHz -> Fcy = 2 MHz；預除 1:8 -> 250 kHz (4 us)
 * 8-bit 模式數 250 次 = 1 ms，故預載 256 - 250 = 6
 */
#include "config.h"
#include "timer0.h"

#define TMR0_RELOAD 6u

static volatile unsigned long ms_ticks = 0;

/* 設定 Timer0：8-bit、內部時脈、預除 1:8、低優先中斷 */
void timer0_init(void)
{
    T0CON = 0b01000010;         /* TMR0ON=0, T08BIT=1, T0CS=0, PSA=0, PS=010 (1:8) */
    TMR0L = TMR0_RELOAD;
    INTCON2bits.TMR0IP = 0;     /* 低優先 */
    INTCONbits.TMR0IF = 0;
    INTCONbits.TMR0IE = 1;
    T0CONbits.TMR0ON = 1;
}

/* Timer0 中斷處理：重新預載並累加毫秒 */
void timer0_isr(void)
{
    TMR0L += TMR0_RELOAD;       /* 用 += 補償進入 ISR 的延遲 */
    INTCONbits.TMR0IF = 0;
    ms_ticks++;
}

/* 讀取毫秒計數：32-bit 要分 4 次讀，先關低優先中斷避免讀到一半被 Timer0 改掉
 * 注意：只能在 interrupts_enable() 之後呼叫，否則會提早打開中斷 */
unsigned long millis(void)
{
    unsigned long t;
    INTCONbits.GIEL = 0;
    t = ms_ticks;
    INTCONbits.GIEL = 1;
    return t;
}
