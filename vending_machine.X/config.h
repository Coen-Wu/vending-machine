/*
 * config.h - 全專案共用設定：config bits、_XTAL_FREQ、伺服與測試按鈕腳位
 * MCU: PIC18F4520, 內部振盪器 8 MHz (OSCCON = 0x70)
 */
#ifndef CONFIG_H
#define CONFIG_H

#include <xc.h>
#include <stdint.h>

#ifdef CONFIG_DEFINE_BITS
#pragma config OSC = INTIO67    // 內部振盪器，RA6/RA7 當 I/O
#pragma config FCMEN = OFF
#pragma config IESO = OFF
#pragma config PWRT = ON
#pragma config BOREN = SBORDIS
#pragma config BORV = 3
#pragma config WDT = OFF        // 關閉看門狗
#pragma config WDTPS = 32768
#pragma config CCP2MX = PORTC
#pragma config PBADEN = OFF     // RB0..RB4 上電為數位 I/O
#pragma config LPT1OSC = OFF
#pragma config MCLRE = ON
#pragma config STVREN = ON
#pragma config LVP = OFF        // 關閉低電壓燒錄，RB5 可當一般 I/O
#pragma config XINST = OFF
#pragma config CP0 = OFF, CP1 = OFF, CP2 = OFF, CP3 = OFF
#pragma config CPB = OFF, CPD = OFF
#pragma config WRT0 = OFF, WRT1 = OFF, WRT2 = OFF, WRT3 = OFF
#pragma config WRTC = OFF, WRTB = OFF, WRTD = OFF
#pragma config EBTR0 = OFF, EBTR1 = OFF, EBTR2 = OFF, EBTR3 = OFF
#pragma config EBTRB = OFF

/* 共用的板子初始化：振盪器、全數位 I/O、RB 內部上拉 */
static inline void board_init(void)
{
    OSCCON = 0x70;              /* 內部 8 MHz */
    ADCON1 = 0x0F;              /* 全部數位 I/O */
    CMCON  = 0x07;              /* 關閉比較器 */
    INTCON2bits.RBPU = 1;       /* 關閉 PORTB 內部上拉：按鈕已有外部電阻 */
}
#endif

#define _XTAL_FREQ 8000000UL

/* ---- 伺服馬達 (Coen) RC0..RC3：servo.c、main.c 使用 ---- */
#define SERVO_COUNT     4
#define SERVO_LAT       LATC
#define SERVO_TRIS      TRISC
#define SERVO_MASK      0x0F            /* RC0..RC3 */

/* ---- 按鈕：test_servo.c 使用 ----
 * BTN_PRESSED = 按下時讀到的電位（按鈕使用外部電阻）：
 *   0 = 外部上拉、按鈕接 GND（按下讀到 0）
 *   1 = 外部下拉、按鈕接 VDD（按下讀到 1）
 */
#define BTN_PRESSED     0
#define BTN1_PORT       PORTBbits.RB2
#define BTN1_TRIS       TRISBbits.TRISB2

#endif /* CONFIG_H */
