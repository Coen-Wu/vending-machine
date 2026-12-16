/*
 * isr.c - 全專案唯一的中斷服務程式（IPEN=1 雙優先權）
 * 高優先：Timer1（伺服 PWM，時序要求最嚴格）
 *         INT0（投幣）—— PIC18 的 INT0 沒有優先權位元，硬體固定為高優先，
 *         所以 sensor_int0_isr() 只能放在高優先 ISR，且必須很短。
 * 低優先：Timer0（millis）、UART 接收（藍牙）
 * INT1 (RB1) 不開中斷：紅外線遮斷器由主迴圈輪詢，見 sensor.c。
 */
#include "config.h"
#include "isr.h"
#include "timer0.h"
#include "servo.h"
#include "sensor.h"
#include "bt.h"

/* 開啟中斷優先權與全域中斷 */
void interrupts_enable(void)
{
    RCONbits.IPEN = 1;
    IPR1bits.RCIP = 0;          /* UART RX 低優先 */
    INTCONbits.GIEH = 1;
    INTCONbits.GIEL = 1;
}

/* 高優先 ISR：Timer1 伺服 PWM、INT0 投幣 */
void __interrupt(high_priority) isr_high(void)
{
    if (PIE1bits.TMR1IE && PIR1bits.TMR1IF) {
        servo_isr();
    }
    if (INTCONbits.INT0IE && INTCONbits.INT0IF) {
        sensor_int0_isr();
    }
}

/* 低優先 ISR：Timer0、藍牙 UART */
void __interrupt(low_priority) isr_low(void)
{
    if (INTCONbits.TMR0IE && INTCONbits.TMR0IF) {
        timer0_isr();
    }
    if (PIE1bits.RCIE && PIR1bits.RCIF) {
        bt_rx_isr();
    }
}
