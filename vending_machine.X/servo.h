/* servo.h - 8 顆伺服馬達，每條貨道 2 顆，Timer1 中斷產生 PWM，雙擋門出貨
 *
 * 馬達編號：0~3 前擋門（下面，RC0~RC3），4~7 後擋門（上面，RA0~RA3）
 * 貨道 slot（0~3）的前擋門 = 馬達 slot，後擋門 = 馬達 slot + 4
 * 每顆馬達的 CLOSED／OPEN 脈寬在 servo.c 最上面
 * 開機後約 4 秒（8 × SERVO_START_MS）馬達才全部啟動，這段時間 servo_busy() 為 1、不能出貨，
 * 但 servo_is_busy() 只看出貨動作，仍為 0。
 */
#ifndef SERVO_H
#define SERVO_H

#define SERVO_MIN_US        500u    /* 脈寬下限，約 0 度 */
#define SERVO_MAX_US        2400u   /* 脈寬上限，約 180 度 */

#define SERVO_START_MS      500u    /* 開機時每顆馬達隔多久啟動 */

/* 出貨每一步的等待時間，由外殼組實測調整 */
#define SERVO_OPEN_MS       1000u   /* 1. 前擋門轉到 OPEN 後等多久 */
#define SERVO_CLOSE_MS      600u    /* 2. 前擋門轉回 CLOSED 後等多久 */
#define SERVO_REAR_MS       600u    /* 3. 後擋門轉到 CLOSED 後等多久 */
#define SERVO_RELEASE_MS    1000u   /* 4. 後擋門轉回 OPEN 後等多久 */

/* 初始化 8 支馬達腳與 Timer1（高優先中斷）；馬達由 servo_update() 一顆一顆啟動 */
void servo_init(void);
/* 設定馬達 (0..7) 的脈寬，超出 500..2400 us 會被限制；參數是馬達編號，不是貨道 */
void servo_set(unsigned char motor, unsigned int us);
/* 開始 slot (0..3) 的出貨動作，非阻塞；忙碌中回傳 0，成功啟動回傳 1 */
unsigned char servo_dispense(unsigned char slot);
/* slot 是否還在出貨動作中；開機還沒啟動完也算忙碌 */
unsigned char servo_busy(unsigned char slot);
/* 任何一條貨道還在出貨動作中回傳 1 */
unsigned char servo_is_busy(void);
/* 在 main 迴圈中持續呼叫，推進出貨狀態機 */
void servo_update(void);
/* 由 isr.c 高優先 ISR 在 TMR1IF 時呼叫 */
void servo_isr(void);

#endif
