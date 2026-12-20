/*
 * button.c - 按鈕
 * 商品鍵 RB2~RB5 回傳 1~4，確認鍵 RA4 回傳 5，沒按回傳 0。
 * 三腳按鈕模組（VCC、GND、OUT），模組上已有電阻，按下時 OUT 輸出 1。
 *   這個電位還沒實際量過；如果按下是 0，改 read_raw() 的判斷。
 * 防彈跳：5 顆的狀態連續 30 ms 都不變才算數，用 millis() 計時，不用 delay。
 * 按一下只回報一次：按住不放之後都回傳 0，放開再按才算下一次。
 * 同時按多顆：每顆用一個 bit 分開記，只回報新按下的，
 *   所以按住的鍵不會因為別顆放開又回報一次，也不會擋住別顆。
 *   相隔不到 30 ms 按下的算一起按，只回報編號最小的，其他忽略。
 */
#include "config.h"
#include "button.h"
#include "timer0.h"

/* 按鈕狀態：bit 0~4 = 按鈕 1~5，1 = 按著 */
static unsigned char last_raw = 0;      /* 上一次讀到的狀態，還沒確認 */
static unsigned long raw_t0 = 0;        /* last_raw 從什麼時候開始維持不變 */
static unsigned char stable = 0;        /* 已經確認的狀態（穩定超過 30 ms） */

/* 5 支按鈕腳設成輸入 */
void buttons_init(void)
{
    TRISBbits.TRISB2 = 1;
    TRISBbits.TRISB3 = 1;
    TRISBbits.TRISB4 = 1;
    TRISBbits.TRISB5 = 1;
    TRISAbits.TRISA4 = 1;
}

/* 讀現在按著哪幾顆（還沒防彈跳） */
static unsigned char read_raw(void)
{
    unsigned char raw = 0;
    if (PORTBbits.RB2 == 1) raw |= 0x01;
    if (PORTBbits.RB3 == 1) raw |= 0x02;
    if (PORTBbits.RB4 == 1) raw |= 0x04;
    if (PORTBbits.RB5 == 1) raw |= 0x08;
    if (PORTAbits.RA4 == 1) raw |= 0x10;
    return raw;
}

/* 回傳這次新按下的按鈕 1~5，沒有就回傳 0 */
unsigned char read_button(void)
{
    unsigned char raw = read_raw();
    unsigned long now = millis();
    unsigned char pressed, b;

    if (raw != last_raw) {              /* 有按鈕變了：重新計時 */
        last_raw = raw;
        raw_t0 = now;
        return 0;
    }
    if (now - raw_t0 < 30) return 0;    /* 還沒穩定 30 ms：可能在彈跳 */

    pressed = raw & (unsigned char)~stable;     /* 現在按著、之前沒按的 */
    stable = raw;
    for (b = 1; b <= 5; b++) {
        if (pressed & 0x01) return b;   /* 一起按時回報編號最小的 */
        pressed >>= 1;
    }
    return 0;                           /* 沒有新按下的：按住、放開或沒按 */
}
