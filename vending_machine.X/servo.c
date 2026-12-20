/*
 * servo.c - 以 Timer1 中斷產生 8 路伺服 PWM，雙擋門出貨
 *
 * 20 ms 週期切成 8 個 2.5 ms 時槽，每個時槽服務一顆馬達：
 *   時槽開始：腳位拉高，Timer1 設為 pulse_us 後中斷
 *   脈寬結束：腳位拉低，Timer1 設為 (2500 - pulse_us) 後中斷
 * Timer1 預除 1:1，Fcy = 2 MHz -> 每 tick 0.5 us。
 * 同一時間只有一支馬達腳是高電位。
 *
 * 時間夠不夠：脈寬最大 2400 us，時槽剩 100 us = 200 個指令週期，
 * servo_isr 加上進出中斷約 60~80 個週期，夠用。
 * 投幣中斷剛好同時發生時，那一次脈寬會多幾 us（不到 1 度），馬達看不出來。
 *
 * 出貨順序（以主程式為準；servo_test.X 裡的順序和後擋門脈寬是較早的版本，已經不同）：
 *   1. 前擋門 -> OPEN，第 1 個商品滑出
 *   2. 前擋門 -> CLOSED
 *   3. 後擋門打開（用 SERVO_CLOSED_US），下一個商品滑到前擋門
 *   4. 後擋門關上（用 SERVO_OPEN_US），擋住其餘商品
 * 平常前、後擋門都關著。後擋門裝的方向和前擋門相反：
 * 後擋門的 SERVO_OPEN_US 是實際關著，SERVO_CLOSED_US 是實際打開。
 * 開機時一顆一顆啟動，避免 8 顆同時動太耗電。
 */
#include "config.h"
#include "servo.h"
#include "timer0.h"

#define SLOT_US         2500u                      /* 每顆馬達的時槽長度 */
#define US_TO_TICKS(u)  ((unsigned int)((u) * 2u))  /* 微秒換成 Timer1 tick（0.5 us） */

/* 每顆馬達的 CLOSED／OPEN 脈寬（us），可個別微調，以這裡為準（servo_test 的後擋門數值較舊）
 * 馬達 0~3 = 前擋門（下面），4~7 = 後擋門（上面）
 * 後擋門（4~7）名稱和實際相反，見上面出貨順序的說明 */
static const unsigned int SERVO_CLOSED_US[8] = {2400, 2400, 2400, 2400, 1500, 1500, 2000, 2000};
static const unsigned int SERVO_OPEN_US[8]   = {1000, 1000, 1000, 1000,  500,  500,  500,  500};

/* 每條貨道的出貨步驟，對應上面的 1~4 步 */
typedef enum { DS_IDLE, DS_OPEN, DS_CLOSE, DS_REAR, DS_RELEASE } disp_state_t;

static volatile unsigned int pulse_us[8];          /* 每顆馬達的脈寬，0 = 還沒啟動 */
static volatile unsigned char  cur_slot = 0;       /* ISR 目前服務第幾顆馬達 */
static volatile unsigned char  pin_high = 0;       /* 1 = 這顆的腳正在輸出高電位 */

static disp_state_t disp_state[4];                 /* 每條貨道的出貨步驟 */
static unsigned long     disp_t0[4];               /* 這一步開始的時間 */

static unsigned char started = 0;       /* 開機已啟動幾顆馬達，8 = 全部完成 */
static unsigned long start_t0 = 0;      /* 上一顆啟動的時間 */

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
    LATA  &= 0xF0;              /* RA0~RA3 輸出 0，RA4（確認鍵）不動 */
    TRISA &= 0xF0;              /* RA0~RA3 設成輸出 */
    for (i = 0; i < 4; i++) {
        pulse_us[i]     = 0;        /* 0 = 還不送訊號，由 servo_update() 一顆一顆啟動 */
        pulse_us[i + 4] = 0;
        disp_state[i] = DS_IDLE;
    }
    started = 0;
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
void servo_set(unsigned char motor, unsigned int us)
{
    if (motor >= 8) return;
    if (us < SERVO_MIN_US) us = SERVO_MIN_US;
    if (us > SERVO_MAX_US) us = SERVO_MAX_US;
    /* 16-bit 寫入要分 2 次，先關高優先中斷避免 servo_isr 讀到一半
     * 注意：只能在 interrupts_enable() 之後呼叫 */
    INTCONbits.GIEH = 0;
    pulse_us[motor] = us;
    INTCONbits.GIEH = 1;
}

/* 啟動出貨：前擋門先打開，之後交給 servo_update() */
unsigned char servo_dispense(unsigned char slot)
{
    if (slot >= 4 || servo_busy(slot)) return 0;
    servo_set(slot, SERVO_OPEN_US[slot]);
    disp_t0[slot] = millis();
    disp_state[slot] = DS_OPEN;
    return 1;
}

/* 查詢是否忙碌 */
unsigned char servo_busy(unsigned char slot)
{
    if (slot >= 4) return 0;
    if (started < 8) return 1;          /* 開機還沒啟動完，先不能出貨 */
    return disp_state[slot] != DS_IDLE;
}

/* 任一貨道忙碌 */
unsigned char servo_is_busy(void)
{
    unsigned char i;
    for (i = 0; i < 4; i++) {
        if (disp_state[i] != DS_IDLE) return 1;
    }
    return 0;
}

/* 非阻塞出貨狀態機：每一步時間到就換下一步 */
void servo_update(void)
{
    unsigned char i;
    unsigned long now = millis();

    /* 開機：每隔 SERVO_START_MS 啟動一顆 */
    if (started < 8 && now - start_t0 >= SERVO_START_MS) {
        if (started < 4) servo_set(started, SERVO_CLOSED_US[started]);  /* 前擋門 CLOSED */
        else             servo_set(started, SERVO_OPEN_US[started]);    /* 後擋門關著（SERVO_OPEN_US） */
        started++;
        start_t0 = now;
    }

    for (i = 0; i < 4; i++) {
        switch (disp_state[i]) {
        case DS_OPEN:       /* 商品滑出 -> 前擋門 CLOSED */
            if (now - disp_t0[i] >= SERVO_OPEN_MS) {
                servo_set(i, SERVO_CLOSED_US[i]);
                disp_t0[i] = now;
                disp_state[i] = DS_CLOSE;
            }
            break;
        case DS_CLOSE:      /* 前擋門到位 -> 後擋門打開 */
            if (now - disp_t0[i] >= SERVO_CLOSE_MS) {
                servo_set(i + 4, SERVO_CLOSED_US[i + 4]);
                disp_t0[i] = now;
                disp_state[i] = DS_REAR;
            }
            break;
        case DS_REAR:       /* 後擋門到位 -> 後擋門關上 */
            if (now - disp_t0[i] >= SERVO_REAR_MS) {
                servo_set(i + 4, SERVO_OPEN_US[i + 4]);
                disp_t0[i] = now;
                disp_state[i] = DS_RELEASE;
            }
            break;
        case DS_RELEASE:    /* 後擋門到位 -> 完成 */
            if (now - disp_t0[i] >= SERVO_RELEASE_MS) {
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

    if (pin_high == 0 && p == 0) {
        /* 這顆還沒啟動：腳位保持低電位，直接等下一個時槽 */
        tmr1_load(US_TO_TICKS(SLOT_US));
        cur_slot++;
        if (cur_slot == 8) cur_slot = 0;
    } else if (pin_high == 0) {
        /* 時槽開始：拉高這顆的腳，過 p 微秒再進來 */
        if (cur_slot == 0) LATCbits.LATC0 = 1;
        if (cur_slot == 1) LATCbits.LATC1 = 1;
        if (cur_slot == 2) LATCbits.LATC2 = 1;
        if (cur_slot == 3) LATCbits.LATC3 = 1;
        if (cur_slot == 4) LATAbits.LATA0 = 1;
        if (cur_slot == 5) LATAbits.LATA1 = 1;
        if (cur_slot == 6) LATAbits.LATA2 = 1;
        if (cur_slot == 7) LATAbits.LATA3 = 1;
        tmr1_load(US_TO_TICKS(p));
        pin_high = 1;
    } else {
        /* 脈衝結束：拉低這顆的腳，等時槽剩下的時間，換下一顆 */
        if (cur_slot == 0) LATCbits.LATC0 = 0;
        if (cur_slot == 1) LATCbits.LATC1 = 0;
        if (cur_slot == 2) LATCbits.LATC2 = 0;
        if (cur_slot == 3) LATCbits.LATC3 = 0;
        if (cur_slot == 4) LATAbits.LATA0 = 0;
        if (cur_slot == 5) LATAbits.LATA1 = 0;
        if (cur_slot == 6) LATAbits.LATA2 = 0;
        if (cur_slot == 7) LATAbits.LATA3 = 0;
        tmr1_load(US_TO_TICKS(SLOT_US - p));
        pin_high = 0;
        cur_slot++;
        if (cur_slot == 8) cur_slot = 0;
    }
}
