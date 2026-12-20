/*
 * bt.h - HM-10 藍牙（BLE）指令處理，走 EUSART（RC6 TX、RC7 RX），9600 8N1
 *
 * 手機 App 透過 HM-10 送文字指令，這個模組解析指令、操作帳戶（account.c），
 * 再把結果回覆給手機；需要販賣機動作的事情（登入、出貨）用「事件」通知 machine.c。
 *
 * 協定：一行一個指令，以 '\n' 結尾，不分大小寫。回覆都以 "\r\n" 結尾。
 *   REG,<name>,<pin>     OK,BAL=0（註冊成功並直接登入）| ERR,TAKEN | ERR,FULL | ERR
 *                        name 為 1~8 個英文字母或數字，pin 為 4 位數字，最多 8 個帳戶
 *   LOGIN,<name>,<pin>   OK,BAL=<n> | ERR
 *   BUY,<item>           OK,BAL=<n> | ERR | BUSY（出貨中，machine_is_busy() 為 1）
 *   BAL                  OK,BAL=<n> | ERR
 *   LOGOUT               OK
 *
 * 退款：BUY 已經扣款，但 machine.c 發現該商品賣完或貨道忙碌而無法出貨時，
 *   會把錢退回帳戶，並另外送出 REFUND,BAL=<n>（n 為退款後的餘額）。
 * ADD（從手機直接儲值）已停用：等於可以免費加錢，所以錢只能從投幣進來
 *   （登入時把機器上的 credit 存進帳戶，或在帳戶模式下投幣）。
 *
 * 手機斷線（HM-10 送出 "OK+LOST"）會自動登出。沒有「登出事件」：
 *   目前有沒有人登入，一律問 account_is_logged_in()。
 * BUY 扣款後，在 bt_buy_event() 被取走之前不再處理任何輸入，
 *   所以 machine.c 出貨或退款時，買的人一定還登入著。
 *
 * 需要 machine.c 提供：unsigned char machine_is_busy(void);
 */
#ifndef BT_H
#define BT_H

/* 初始化 EUSART 與帳戶（會呼叫 account_init()）；要在 interrupts_enable() 之前呼叫，
 * 會阻塞 300 ms 等 HM-10 開機 */
void bt_init(void);

/* 由 isr.c 的低優先 ISR 在 RCIF 時呼叫：把收到的位元組放進接收緩衝區 */
void bt_rx_isr(void);

/* 主迴圈每圈呼叫，不阻塞：組出完整的一行並執行指令，再送出一個待傳位元組 */
void bt_task(void);

/* 事件：每個事件只回報一次，讀取後就清除 */
unsigned char bt_login_event(void);     /* 有人註冊或登入成功 */
unsigned char bt_buy_event(void);       /* 商品 1~4，已經扣款；machine.c 必須出貨或退款 */
unsigned char bt_balance_event(void);   /* 餘額經由藍牙改變了（登入、購買） */

/* 把文字放進傳送緩衝區，不阻塞；緩衝區滿了，多出來的字會被丟掉 */
void bt_send(const char *s);

#endif
