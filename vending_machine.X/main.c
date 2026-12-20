/*
 * main.c - 主程式：初始化硬體和所有模組，然後不停執行狀態機（machine.c）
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
