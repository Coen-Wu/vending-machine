/* servo.h - 4 顆伺服馬達 (RC0..RC3)，Timer1 中斷產生 PWM */
#ifndef SERVO_H
#define SERVO_H

#define SERVO_MIN_US        500u    /* 脈寬下限，約 0 度 */
#define SERVO_MAX_US        2400u   /* 脈寬上限，約 180 度 */
#define SERVO_CLOSED_US     1000u   /* 門關閉位置 */
#define SERVO_OPEN_US       2000u   /* 門打開位置 */
#define SERVO_HOLD_MS       300u    /* 開門後停留時間：太久會掉兩個，由外殼組實測調整 */
#define SERVO_SETTLE_MS     500u    /* 關門後等馬達到位的時間 */

/* 初始化 RC0..RC3 輸出與 Timer1（高優先中斷），所有門設為關閉 */
void servo_init(void);
/* 設定 slot (0..3) 的脈寬，超出 500..2400 us 會被限制 */
void servo_set(unsigned char slot, unsigned int us);
/* 開始 slot 的出貨動作（開門→停留→關門），非阻塞；忙碌中回傳 0，成功啟動回傳 1 */
unsigned char servo_dispense(unsigned char slot);
/* slot 是否還在出貨動作中 */
unsigned char servo_busy(unsigned char slot);
/* 任何一顆馬達還在出貨動作中回傳 1 */
unsigned char servo_is_busy(void);
/* 在 main 迴圈中持續呼叫，推進出貨狀態機 */
void servo_update(void);
/* 由 isr.c 高優先 ISR 在 TMR1IF 時呼叫 */
void servo_isr(void);

#endif
