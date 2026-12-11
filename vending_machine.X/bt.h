/*
 * bt.h - HM-10 藍牙，EUSART RC6 (TX) / RC7 (RX)，9600 8N1（負責：林勁博）
 *
 * 手機送一行文字（'\n' 結尾，'\r' 會被忽略，大小寫都可以），PIC 回一行（"\r\n" 結尾）：
 *   LOGIN,COEN,1234   -> OK,BAL=100     帳號或 PIN 錯 -> ERR
 *   BUY,1             -> OK,BAL=90      沒登入、錢不夠、編號錯 -> ERR；出貨中 -> BUSY
 *   ADD,50            -> OK,BAL=140     沒登入、金額不對、超過上限 -> ERR
 *   BAL               -> OK,BAL=140     查餘額，沒登入 -> ERR
 *   LOGOUT            -> OK
 *   其他              -> ERR
 * 手機斷線（HM-10 送 OK+LOST）也會自動登出。
 *
 * 需要 main.c 提供：unsigned char machine_is_busy(void);  出貨中回傳 1
 */
#ifndef BT_H
#define BT_H

/* 設定 EUSART、呼叫 account_init()，並開 HM-10 的連線通知。
 * 在 interrupts_enable() 之前呼叫；裡面會等 HM-10 開機 300 ms */
void bt_init(void);

/* 由 isr.c 低優先 ISR 在 RCIF 時呼叫：只把收到的字放進 buffer */
void bt_rx_isr(void);

/* 主迴圈每一圈都要呼叫：解析收到的指令、送出回覆（不會卡住） */
void bt_task(void);

/* 以下事件都是「讀一次就清掉」 */
/* 藍牙登入成功 */
unsigned char bt_login_event(void);
/* 藍牙送 LOGOUT 或手機斷線 */
unsigned char bt_logout_event(void);
/* 藍牙 BUY 成功（已經扣款）：回傳商品編號 1..4，主程式要負責出貨；沒有回傳 0 */
unsigned char bt_buy_event(void);
/* 藍牙改了餘額（BUY、ADD、換帳號登入），主程式可以重畫 LCD */
unsigned char bt_balance_event(void);

/* 主程式想主動傳訊息給手機時用，例如 bt_send("DONE\r\n"); 不會卡住 */
void bt_send(const char *s);

#endif
