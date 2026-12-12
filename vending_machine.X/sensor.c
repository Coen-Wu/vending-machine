/*
 * sensor.c - 投幣感測器（紅外線反射式模組，LM393 輸出）RB0 / INT0
 * 模組偵測到硬幣時 OUT 輸出低電位，所以用下降緣觸發。
 *
 * 防重複計數：硬幣在感測範圍邊緣時訊號會抖動，一枚可能觸發好幾次。
 *   中斷裡計數 +1 後先關掉 INT0，抖動就不會再觸發；
 *   sensor_coin_take()（主迴圈每圈呼叫）等 100 ms 後再重新打開 INT0。
 *   出貨中主迴圈不呼叫 sensor_coin_take()，所以出貨中連投兩枚，第二枚會漏掉。
 *   （計時放在主迴圈，因為高優先中斷裡呼叫 millis() 可能讀到 Timer0 改到一半的值）
 */
#include "config.h"
#include "sensor.h"
#include "timer0.h"

static volatile unsigned char coin_pending = 0;    /* 還沒被主程式拿走的硬幣數 */
static unsigned char locking = 0;                   /* 1 = INT0 關著，正在計時 */
static unsigned long lock_t0;                       /* 開始關閉的時間 */

/* 設定 RB0 輸入、下降緣觸發 INT0 */
void sensor_init(void)
{
    TRISBbits.TRISB0 = 1;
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
