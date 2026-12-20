/*
 * main.c - 主程式：初始化硬體和所有模組，然後不停執行狀態機（machine.c）
 *
 * 這裡只做硬體設定，販賣機的邏輯都在 machine.c。
 * 初始化順序：各模組 init（bt_init 要在開中斷前）-> interrupts_enable() -> machine_init()
 * （machine_init() 會呼叫 millis()，必須在中斷開啟之後）。
 * 只有這個檔案定義 CONFIG_DEFINE_BITS，config bits 和 board_init() 才只編譯一次。
 */
#define CONFIG_DEFINE_BITS
#include "config.h"
#include "timer0.h"
#include "servo.h"
#include "isr.h"
#include "sensor.h"
#include "button.h"
#include "lcd.h"
#include "bt.h"
#include "machine.h"

/* 主程式：初始化所有模組後執行狀態機 */
void main(void)
{
    board_init();
    timer0_init();
    servo_init();
    sensor_init();
    buttons_init();
    lcd_init();
    bt_init();
    interrupts_enable();

    machine_init();                 /* 要在中斷開啟之後 */
    while (1) machine_step();
}
