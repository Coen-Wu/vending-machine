/* timer0.h - Timer0 系統計時（1 ms tick），提供全專案共用的 millis() */
#ifndef TIMER0_H
#define TIMER0_H

/* 初始化 Timer0 為 1 ms 中斷（低優先），需另外開全域中斷 */
void timer0_init(void);
/* 回傳開機後經過的毫秒數（讀取時暫關低優先中斷，確保 32-bit 讀取完整）
 * 不可在高優先 ISR 裡或 interrupts_enable() 之前呼叫 */
unsigned long millis(void);
/* 由 isr.c 的低優先 ISR 在 TMR0IF 時呼叫 */
void timer0_isr(void);

#endif
