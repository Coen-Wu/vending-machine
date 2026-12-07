/*
 * sensor.c - 投幣感測器（負責：Chenghan）
 * 目前為暫代版本：INT0 下降緣計數，可先接一顆按鈕模擬投幣。
 * TODO(Chenghan)：依實際紅外線模組調整觸發邊緣與防誤觸。
 */
#include "config.h"
#include "sensor.h"

static volatile unsigned char coin_pending = 0;

void sensor_init(void)
{
    TRISBbits.TRISB0 = 1;
    INTCON2bits.INTEDG0 = 0;    /* 下降緣 */
    INTCONbits.INT0IF = 0;
    INTCONbits.INT0IE = 1;
}

void sensor_int0_isr(void)
{
    INTCONbits.INT0IF = 0;
    if (coin_pending < 255u) coin_pending++;
}

unsigned char sensor_coin_take(void)
{
    unsigned char n;
    unsigned char gieh = INTCONbits.GIEH;
    INTCONbits.GIEH = 0;        /* coin_pending 由高優先 ISR 修改 */
    n = coin_pending;
    coin_pending = 0;
    INTCONbits.GIEH = gieh;
    return n;
}
