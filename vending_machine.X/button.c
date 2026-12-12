/*
 * button.c - 按鈕
 * 商品鍵 RB2~RB5 回傳 1~4，確認鍵 RA4 回傳 5，沒按回傳 0。
 * 外接電阻，按下時讀到 0（如果實際接法按下是 1，把下面 read_raw() 裡的 0 改成 1）。
 * 防彈跳：讀到的按鈕連續 30 ms 不變才算數，用 millis() 計時，不用 delay。
 * 按一下只回報一次：按住不放之後都回傳 0，放開再按才算下一次。
 */
#include "config.h"
#include "button.h"
#include "timer0.h"

static unsigned char last_raw = 0;      /* 上一次讀到的按鈕，還沒確認 */
static unsigned long raw_t0 = 0;        /* last_raw 從什麼時候開始維持不變 */
static unsigned char stable = 0;        /* 已經確認的按鈕（穩定超過 30 ms） */

/* 5 支按鈕腳設成輸入 */
void buttons_init(void)
{
    TRISBbits.TRISB2 = 1;
    TRISBbits.TRISB3 = 1;
    TRISBbits.TRISB4 = 1;
    TRISBbits.TRISB5 = 1;
    TRISAbits.TRISA4 = 1;
}

/* 讀現在按著哪顆（還沒防彈跳）；同時按多顆回傳編號最小的 */
static unsigned char read_raw(void)
{
    if (PORTBbits.RB2 == 0) return 1;
    if (PORTBbits.RB3 == 0) return 2;
    if (PORTBbits.RB4 == 0) return 3;
    if (PORTBbits.RB5 == 0) return 4;
    if (PORTAbits.RA4 == 0) return 5;
    return 0;
}

/* 回傳這次新按下的按鈕 1~5，沒有就回傳 0 */
unsigned char read_button(void)
{
    unsigned char raw = read_raw();
    unsigned long now = millis();

    if (raw != last_raw) {              /* 讀到的值變了：重新計時 */
        last_raw = raw;
        raw_t0 = now;
        return 0;
    }
    if (now - raw_t0 < 30) return 0;    /* 還沒穩定 30 ms：可能在彈跳 */

    if (raw != stable) {                /* 穩定了而且跟之前不同：真的按下或放開 */
        stable = raw;
        return stable;                  /* 按下回傳 1~5，放開時是 0 */
    }
    return 0;                           /* 按住不放，或一直沒按 */
}
