/* lcd.h - LCD 1602 文字顯示，4-bit 模式，只寫不讀
 * 接線：RD0~RD3 -> D4~D7，RD4 -> RS，RD5 -> E，RW 接 GND */
#ifndef LCD_H
#define LCD_H

/* 開機初始化，只呼叫一次（約 50 ms） */
void lcd_init(void);
/* 顯示兩行字：每行不足 16 格補空白、超過截斷，所以會直接蓋掉舊畫面（約 1.5 ms） */
void lcd_show(const char *line1, const char *line2);

#endif
