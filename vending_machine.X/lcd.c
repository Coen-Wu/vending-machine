/*
 * lcd.c - LCD 1602，4-bit 模式
 * 接線：RD0~RD3 -> D4~D7，RD4 -> RS，RD5 -> E，RW 接 GND（只寫不讀）
 *
 * 每個字元分兩次送：先送高 4 位，再送低 4 位。
 * 送完固定等 50 us（LCD 處理一個字元最多約 40 us），不讀 LCD 忙碌旗標。
 * 不用 0x01 清除指令（要等 1.6 ms），改成每行都寫滿 16 格來蓋掉舊字。
 */
#include "config.h"
#include "lcd.h"

/* 把 4 位元放到 RD0~RD3，E 拉高再拉低，LCD 在 E 落下時讀進去 */
static void lcd_write4(unsigned char n)
{
    LATD = (LATD & 0xF0) | (n & 0x0F);  /* 只改 RD0~RD3，RD4（RS）、RD5（E）不動 */
    LATDbits.LATD5 = 1;                 /* E 拉高 */
    __delay_us(1);
    LATDbits.LATD5 = 0;                 /* E 拉低：LCD 讀進資料 */
}

/* 送一個 8 位元：rs = 0 是指令，rs = 1 是字元 */
static void lcd_send(unsigned char rs, unsigned char b)
{
    LATDbits.LATD4 = rs;
    lcd_write4(b >> 4);                 /* 先送高 4 位 */
    lcd_write4(b);                      /* 再送低 4 位 */
    __delay_us(50);                     /* 等 LCD 處理完 */
}

/* 開機初始化：照規格書的固定流程，切成 4-bit、2 行、開顯示 */
void lcd_init(void)
{
    LATD  &= 0xC0;                      /* RD0~RD5 先輸出 0 */
    TRISD &= 0xC0;                      /* RD0~RD5 設成輸出，RD6、RD7 不動 */

    __delay_ms(40);                     /* 等 LCD 上電穩定 */
    LATDbits.LATD4 = 0;                 /* 以下都是指令 */
    lcd_write4(0x3); __delay_ms(5);     /* 先強制回到 8-bit，連送 3 次 */
    lcd_write4(0x3); __delay_us(150);
    lcd_write4(0x3); __delay_us(150);
    lcd_write4(0x2); __delay_us(150);   /* 切成 4-bit */

    lcd_send(0, 0x28);                  /* 4-bit、2 行、5x8 字型 */
    lcd_send(0, 0x0C);                  /* 開顯示、關游標、不閃爍 */
    lcd_send(0, 0x06);                  /* 寫一個字後游標往右移 */
    lcd_send(0, 0x01);                  /* 清除畫面（開機只做這一次） */
    __delay_ms(2);
}

/* 移到第 row 行（0 或 1）開頭，寫 s，寫滿 16 格 */
static void lcd_line(unsigned char row, const char *s)
{
    unsigned char i;
    lcd_send(0, row == 0 ? 0x80 : 0xC0);    /* 0x80 = 第 1 行開頭，0xC0 = 第 2 行開頭 */
    for (i = 0; i < 16; i++) {
        if (*s) lcd_send(1, *s++);           /* 還有字就寫字 */
        else    lcd_send(1, ' ');            /* 字寫完了就補空白 */
    }
}

/* 顯示兩行字，直接蓋掉舊畫面 */
void lcd_show(const char *line1, const char *line2)
{
    lcd_line(0, line1);
    lcd_line(1, line2);
}
