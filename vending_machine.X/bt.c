/*
 * bt.c - 藍牙（負責：林勁博）
 * TODO(林勁博)：UART 設定、指令解析、登入/登出事件。
 * 出貨中回覆 BUSY# 時呼叫 main.c 的 machine_is_busy()。
 */
#include "config.h"
#include "bt.h"

extern unsigned char machine_is_busy(void);

void bt_init(void)
{
}

void bt_rx_isr(void)
{
    volatile unsigned char c = RCREG;     /* 讀出以清除 RCIF */
    (void)c;
}

unsigned char bt_login_event(void)
{
    return 0;
}

unsigned char bt_logout_event(void)
{
    return 0;
}
