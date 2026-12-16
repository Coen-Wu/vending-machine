/*
 * sensor.c - 兩個紅外線感測器：投幣 RB0 / INT0，遮斷器 RB1
 *
 * 投幣：紅外線反射式模組，LM393 輸出。
 * 模組偵測到硬幣時 OUT 輸出低電位，所以用下降緣觸發。
 *
 * 防重複計數：硬幣在感測範圍邊緣時訊號會抖動，一枚可能觸發好幾次。
 *   中斷裡計數 +1 後先關掉 INT0，抖動就不會再觸發；
 *   sensor_coin_take()（主迴圈每圈呼叫）等 100 ms 後再重新打開 INT0。
 *   出貨中主迴圈不呼叫 sensor_coin_take()，所以出貨中連投兩枚，第二枚會漏掉。
 *   （計時放在主迴圈，因為高優先中斷裡呼叫 millis() 可能讀到 Timer0 改到一半的值）
 *
 * 遮斷器：光束被擋住時 OUT 輸出低電位，跟投幣模組一樣。
 *   只要分得出幾百毫秒的長短，所以不用中斷，由主迴圈輪詢，也不會影響伺服馬達。
 */
#include "config.h"
#include "sensor.h"
#include "timer0.h"

static volatile unsigned char coin_pending = 0;    /* 還沒被主程式拿走的硬幣數 */
static unsigned char locking = 0;                   /* 1 = INT0 關著，正在計時 */
static unsigned long lock_t0;                       /* 開始關閉的時間 */

static unsigned char beam_last = 0;                 /* 上次讀到的值，1 = 擋住，還沒確認 */
static unsigned long beam_t0 = 0;                   /* 從什麼時候開始維持這個值 */
static unsigned char beam_stable = 0;               /* 已確認的值 */

/* 設定 RB0、RB1 輸入，RB0 下降緣觸發 INT0 */
void sensor_init(void)
{
    TRISBbits.TRISB0 = 1;
    TRISBbits.TRISB1 = 1;
    INTCON2bits.INTEDG0 = 0;    /* 下降緣：硬幣擋到時 OUT 從高變低 */
    INTCONbits.INT0IF = 0;
    INTCONbits.INT0IE = 1;
}

/* INT0 中斷（由 isr.c 呼叫）：計數 +1，關掉 INT0 擋住後面的抖動 */
void sensor_int0_isr(void)
{
    INTCONbits.INT0IF = 0;
    INTCONbits.INT0IE = 0;
    if (coin_pending < 255) coin_pending++;
}

/* 回傳上次呼叫後新投入的硬幣數，並歸零 */
unsigned char sensor_coin_take(void)
{
    unsigned char n;

    /* 防重複計數：INT0 被中斷關掉後，過 100 ms 再打開 */
    if (INTCONbits.INT0IE == 0) {
        if (locking == 0) {                         /* 剛被關掉：開始計時 */
            locking = 1;
            lock_t0 = millis();
        } else if (millis() - lock_t0 >= 100) {     /* 過了 100 ms：重新打開 */
            locking = 0;
            INTCONbits.INT0IF = 0;                  /* 清掉鎖定期間抖動留下的旗標 */
            INTCONbits.INT0IE = 1;
        }
    }

    /* 拿走累積的硬幣數 */
    INTCONbits.GIEH = 0;        /* 讀取和歸零之間不能被投幣中斷插進來 */
    n = coin_pending;
    coin_pending = 0;
    INTCONbits.GIEH = 1;
    return n;
}

/* 光束被擋住回傳 1；讀到的值維持 20 ms 才算數，跟按鈕防彈跳一樣 */
unsigned char sensor_beam_blocked(void)
{
    unsigned char raw = (PORTBbits.RB1 == 0);       /* 擋住時 OUT = 0 */
    unsigned long now = millis();

    if (raw != beam_last) {
        beam_last = raw;
        beam_t0 = now;
    } else if (now - beam_t0 >= 20) {
        beam_stable = raw;
    }
    return beam_stable;
}
