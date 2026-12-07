/* button.h - 商品鍵 RB2..RB5、確認鍵 RA4，外接電阻（負責：Chenghan） */
#ifndef BUTTON_H
#define BUTTON_H

void    buttons_init(void);
/* 1..4 商品鍵、5 確認鍵、0 沒按；含防彈跳，按一下只回報一次；不可阻塞 */
unsigned char read_button(void);

#endif
