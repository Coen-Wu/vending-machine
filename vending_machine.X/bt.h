/*
 * bt.h - HM-10 BLE bridge on EUSART (RC6 TX, RC7 RX), 9600 8N1
 *
 * Protocol: one line per command, '\n' terminated, case-insensitive. Replies end in "\r\n".
 *   REG,<name>,<pin>     OK,BAL=0 (registered and logged in) | ERR,TAKEN | ERR,FULL | ERR
 *                        name 1..8 letters/digits, pin 4 digits, at most 8 accounts
 *   LOGIN,<name>,<pin>   OK,BAL=<n> | ERR
 *   BUY,<item>           OK,BAL=<n> | ERR | BUSY (machine_is_busy())
 *   BAL                  OK,BAL=<n> | ERR
 *   LOGOUT               OK
 * Phone disconnect (HM-10 "OK+LOST") logs out. There is no logout event: ask account_is_logged_in().
 * After a BUY is charged, no further input is handled until bt_buy_event() has taken it, so
 * the buyer is still logged in when main dispenses or refunds it.
 *
 * Requires from main.c: unsigned char machine_is_busy(void);
 */
#ifndef BT_H
#define BT_H

/* Call before interrupts_enable(). Blocks 300 ms for HM-10 boot. Also calls account_init(). */
void bt_init(void);

/* Call from the low-priority ISR when RCIF is set. */
void bt_rx_isr(void);

/* Call every main-loop iteration. Non-blocking. */
void bt_task(void);

/* Events: each returns its value once, then clears. */
unsigned char bt_login_event(void);
unsigned char bt_buy_event(void);       /* item 1..4 already paid for; main must dispense */
unsigned char bt_balance_event(void);   /* balance changed via BLE */

/* Queue text to the phone. Non-blocking; excess is dropped when the buffer is full. */
void bt_send(const char *s);

#endif
