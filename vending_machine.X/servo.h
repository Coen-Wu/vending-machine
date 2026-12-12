/* servo.h - 8 顆伺服馬達，每條貨道 2 顆，Timer1 中斷產生 PWM
 *
 * 馬達編號：0~3 前擋門（下面，RC0~RC3），4~7 後擋門（上面，RA0~RA3）
 * 貨道 slot（0~3）的前擋門 = 馬達 slot，後擋門 = 馬達 slot + 4
 * 每顆馬達的擋住／放行脈寬在 servo.c 最上面
 */
#ifndef SERVO_H
#define SERVO_H

#define SERVO_MIN_US        500u    /* 脈寬下限，約 0 度 */
#define SERVO_MAX_US        2400u   /* 脈寬上限，約 180 度 */

/* 出貨每一步的等待時間，由外殼組實測調整 */
#define SERVO_REAR_MS       300u    /* 後擋門擋住後，等它到位 */
#define SERVO_OPEN_MS       500u    /* 前擋門打開，讓第 1 個商品滑出 */
#define SERVO_CLOSE_MS      300u    /* 前擋門關上 */
#define SERVO_RELEASE_MS    500u    /* 後擋門打開，讓下一個商品滑到前擋門 */

/* 初始化 8 支馬達腳與 Timer1（高優先中斷）；前擋門擋住、後擋門放行 */
void servo_init(void);
/* 設定馬達 (0..7) 的脈寬，超出 500..2400 us 會被限制 */
void servo_set(unsigned char motor, unsigned int us);
/* 開始 slot (0..3) 的出貨動作，非阻塞；忙碌中回傳 0，成功啟動回傳 1 */
unsigned char servo_dispense(unsigned char slot);
/* slot 是否還在出貨動作中 */
unsigned char servo_busy(unsigned char slot);
/* 任何一條貨道還在出貨動作中回傳 1 */
unsigned char servo_is_busy(void);
/* 在 main 迴圈中持續呼叫，推進出貨狀態機 */
void servo_update(void);
/* 由 isr.c 高優先 ISR 在 TMR1IF 時呼叫 */
void servo_isr(void);

#endif
