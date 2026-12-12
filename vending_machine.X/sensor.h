/* sensor.h - 投幣紅外線感測器 RB0/INT0 */
#ifndef SENSOR_H
#define SENSOR_H

/* 設定 RB0 輸入與 INT0 中斷（INT0 硬體固定高優先） */
void    sensor_init(void);
/* 回傳上次呼叫後新投入的硬幣數，並歸零；主迴圈每圈呼叫（也負責防重複計數的計時） */
unsigned char sensor_coin_take(void);
/* 由 isr.c 高優先 ISR 在 INT0IF 時呼叫；必須很短，不可呼叫 delay */
void    sensor_int0_isr(void);

#endif
