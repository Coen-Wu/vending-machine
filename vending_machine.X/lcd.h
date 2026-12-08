/* lcd.h - LCD 1602，4-bit，RD0..RD5（負責：Chenghan） */
#ifndef LCD_H
#define LCD_H

void lcd_init(void);
void lcd_clear(void);
/* row 0/1；超過 16 字截斷，不足補空白；主迴圈會頻繁呼叫，不可長時間 delay */
void lcd_print_line(unsigned char row, const char *s);

#endif
