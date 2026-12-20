/* isr.h - 中斷優先權設定；兩個 ISR 本身在 isr.c，分派到各模組的 *_isr() */
#ifndef ISR_H
#define ISR_H
/* 開啟 IPEN 中斷優先權，並開啟高、低優先全域中斷（各模組 init 之後呼叫） */
void interrupts_enable(void);
#endif
