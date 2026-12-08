/*
 * servo.c - 以 Timer1 中斷產生 4 路伺服 PWM
 *
 * 20 ms 週期切成 4 個 5 ms 時槽，每個時槽服務一顆馬達：
 *   時槽開始：腳位拉高，Timer1 設為 pulse_us 後中斷
 *   脈寬結束：腳位拉低，Timer1 設為 (5000 - pulse_us) 後中斷
 * Timer1 預除 1:1，Fcy = 2 MHz -> 每 tick 0.5 us。
 */
#include "config.h"
#include "servo.h"
#include "timer0.h"

#define SLOT_US         5000u
#define US_TO_TICKS(u)  ((unsigned int)((u) * 2u))

typedef enum { DS_IDLE, DS_OPEN, DS_CLOSING } disp_state_t;

static volatile unsigned int pulse_us[4];
static volatile unsigned char  cur_slot = 0;
static volatile unsigned char  pin_high = 0;

static disp_state_t disp_state[4];
static unsigned long     disp_t0[4];

/* 寫入 Timer1 使其在 ticks 個 tick 後溢位 */
static void tmr1_load(unsigned int ticks)
{
    unsigned int v = (unsigned int)(0u - ticks);
    TMR1H = (unsigned char)(v >> 8);  /* RD16=1：先寫高位元組 */
    TMR1L = (unsigned char)v;
}

/* 初始化伺服輸出腳位與 Timer1 */
void servo_init(void)
{
    unsigned char i;
    LATC  &= 0xF0;              /* RC0~RC3 輸出 0，RC4~RC7 不動 */
    TRISC &= 0xF0;              /* RC0~RC3 設成輸出 */
    for (i = 0; i < 4; i++) {
        pulse_us[i] = SERVO_CLOSED_US;
        disp_state[i] = DS_IDLE;
    }
    cur_slot = 0;
    pin_high = 0;
    T1CON = 0b10000000;         /* RD16=1, 預除 1:1, 內部時脈, 先不啟動 */
    tmr1_load(US_TO_TICKS(100));
    IPR1bits.TMR1IP = 1;        /* 高優先 */
    PIR1bits.TMR1IF = 0;
    PIE1bits.TMR1IE = 1;
    T1CONbits.TMR1ON = 1;
}

/* 設定脈寬（限制在合法範圍） */
void servo_set(unsigned char slot, unsigned int us)
{
    if (slot >= 4) return;
    if (us < SERVO_MIN_US) us = SERVO_MIN_US;
    if (us > SERVO_MAX_US) us = SERVO_MAX_US;
    /* 16-bit 寫入要分 2 次，先關高優先中斷避免 servo_isr 讀到一半
     * 注意：只能在 interrupts_enable() 之後呼叫 */
    INTCONbits.GIEH = 0;
    pulse_us[slot] = us;
    INTCONbits.GIEH = 1;
}

/* 啟動出貨：開門並記錄時間，之後交給 servo_update() */
unsigned char servo_dispense(unsigned char slot)
{
    if (slot >= 4 || disp_state[slot] != DS_IDLE) return 0;
    servo_set(slot, SERVO_OPEN_US);
    disp_t0[slot] = millis();
    disp_state[slot] = DS_OPEN;
    return 1;
}

/* 查詢是否忙碌 */
unsigned char servo_busy(unsigned char slot)
{
    if (slot >= 4) return 0;
    return disp_state[slot] != DS_IDLE;
}

/* 任一馬達忙碌 */
unsigned char servo_is_busy(void)
{
    unsigned char i;
    for (i = 0; i < 4; i++) {
        if (disp_state[i] != DS_IDLE) return 1;
    }
    return 0;
}

/* 非阻塞出貨狀態機：OPEN 停留時間到→關門；CLOSING 等待到位→IDLE */
void servo_update(void)
{
    unsigned char i;
    unsigned long now = millis();
    for (i = 0; i < 4; i++) {
        switch (disp_state[i]) {
        case DS_OPEN:
            if (now - disp_t0[i] >= SERVO_HOLD_MS) {
                servo_set(i, SERVO_CLOSED_US);
                disp_t0[i] = now;
                disp_state[i] = DS_CLOSING;
            }
            break;
        case DS_CLOSING:
            if (now - disp_t0[i] >= SERVO_SETTLE_MS) {
                disp_state[i] = DS_IDLE;
            }
            break;
        default:
            break;
        }
    }
}

/* Timer1 中斷：交替產生脈寬與時槽剩餘時間 */
void servo_isr(void)
{
    unsigned int p = pulse_us[cur_slot];    /* 這顆馬達的脈寬 */

    PIR1bits.TMR1IF = 0;

    if (pin_high == 0) {
        /* 時槽開始：拉高這顆的腳，過 p 微秒再進來 */
        if (cur_slot == 0) LATCbits.LATC0 = 1;
        if (cur_slot == 1) LATCbits.LATC1 = 1;
        if (cur_slot == 2) LATCbits.LATC2 = 1;
        if (cur_slot == 3) LATCbits.LATC3 = 1;
        tmr1_load(US_TO_TICKS(p));
        pin_high = 1;
    } else {
        /* 脈衝結束：拉低這顆的腳，等時槽剩下的時間，換下一顆 */
        if (cur_slot == 0) LATCbits.LATC0 = 0;
        if (cur_slot == 1) LATCbits.LATC1 = 0;
        if (cur_slot == 2) LATCbits.LATC2 = 0;
        if (cur_slot == 3) LATCbits.LATC3 = 0;
        tmr1_load(US_TO_TICKS(SLOT_US - p));
        pin_high = 0;
        cur_slot++;
        if (cur_slot == 4) cur_slot = 0;
    }
}
