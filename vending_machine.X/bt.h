/* bt.h - HM-10 藍牙，EUSART RC6/RC7，9600 8N1（負責：林勁博） */
#ifndef BT_H
#define BT_H

void    bt_init(void);
/* 由 isr.c 低優先 ISR 在 RCIF 時呼叫；必須很短 */
void    bt_rx_isr(void);
/* 登入成功事件，只回報一次 */
unsigned char bt_login_event(void);
/* 手機斷線或送 LOGOUT，只回報一次 */
unsigned char bt_logout_event(void);

#endif
