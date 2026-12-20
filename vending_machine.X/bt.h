/*
 * bt.h - HM-10 藍牙（BLE）模組，接 EUSART（RC6 TX、RC7 RX），9600 8N1
 *
 * 通訊協定：一行一個指令，以 '\n' 結尾，不分大小寫。回覆都以 "\r\n" 結尾。
 *   REG,<name>,<pin>     OK,BAL=0（註冊並登入）| ERR,TAKEN（名稱重複）| ERR,FULL（帳戶滿了）| ERR
 *                        name 1~8 個英文字母或數字，pin 4 位數字，最多 8 個帳戶
 *   LOGIN,<name>,<pin>   OK,BAL=<餘額> | ERR
 *   BUY,<item>           OK,BAL=<餘額> | ERR | BUSY（正在出貨，machine_is_busy()）
 *                        扣款後若該商品賣完，機器會退款並另外送 REFUND,BAL=<餘額>（見 main.c）
 *   BAL                  OK,BAL=<餘額> | ERR（沒登入）
 *   LOGOUT               OK
 * 手機斷線（HM-10 送出 "OK+LOST"）會自動登出。
 * 沒有加值指令：錢只能從投幣進來（ADD 指令已停用，見 bt.c）。
 *
 * 需要 main.c 提供：unsigned char machine_is_busy(void);
 */
#ifndef BT_H
#define BT_H

/* 在 interrupts_enable() 之前呼叫。會等 300 ms 讓 HM-10 開機，也會呼叫 account_init()。 */
void bt_init(void);

/* 由低優先 ISR 在 RCIF 時呼叫：收到的 byte 放進接收緩衝區 */
void bt_rx_isr(void);

/* 主迴圈每圈呼叫，不會阻塞：處理收到的指令、送出一個待傳的 byte */
void bt_task(void);

/* 事件：有事件時回傳一次，讀完就清掉 */
unsigned char bt_login_event(void);     /* 有人登入（LOGIN 或 REG 成功） */
unsigned char bt_logout_event(void);    /* 有人登出（LOGOUT 或斷線） */
unsigned char bt_buy_event(void);       /* 商品 1..4，已經扣款，main 要負責出貨 */
unsigned char bt_balance_event(void);   /* 餘額因藍牙操作改變，要重畫 LCD */

/* 把文字放進傳送緩衝區，不阻塞；緩衝區滿了多的字會被丟掉 */
void bt_send(const char *s);

#endif
