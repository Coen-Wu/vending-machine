/*
 * main.c - 販賣機主程式狀態機（12/7 版）
 *
 *   ST_IDLE    : 待機，還沒投幣也沒登入（可能有上一個人留下的 credit）
 *   ST_CASH    : 現金模式，用機器上的 credit 選商品
 *   ST_ACCOUNT : 帳戶模式（藍牙已登入），用帳戶餘額選商品
 *   ST_SEND    : 已扣款，馬達出貨中
 *   ST_ADMIN   : 管理者模式（待機時用紅外線輸入「長長短」進入）
 *
 * 狀態轉移：
 *   IDLE    --投幣-->            CASH
 *   IDLE    --藍牙登入-->        ACCOUNT（機器上的 credit 存進帳戶）
 *   IDLE    --按任一鍵且機器上還有 credit--> CASH
 *   IDLE    --紅外線長長短-->    ADMIN
 *   CASH    --藍牙登入-->        ACCOUNT（credit 存進帳戶）
 *   CASH    --2 分鐘沒操作-->    IDLE（credit 保留在機器上）
 *   ACCOUNT --登出/斷線/逾時-->  IDLE
 *   CASH / ACCOUNT --確認且錢夠--> SEND --出貨完成--> 回原本的模式（CASH 額度用完則回 IDLE）
 *   ACCOUNT --藍牙 BUY-->        SEND
 *   ADMIN   --按 4 或 1 分鐘沒操作--> IDLE；ADMIN --藍牙登入--> ACCOUNT
 *
 * 操作：商品鍵 1-4 選商品（可改選），確認鍵送出。沒有取消、沒有退幣。
 * 出貨完成後有反應力小遊戲：看到 GO 就擋住紅外線，比紀錄快就從第四道免費送一個；
 * 按任何商品鍵、投幣或藍牙操作會直接結束遊戲。
 * 全部非阻塞，計時一律用 millis()。
 */
#define CONFIG_DEFINE_BITS
#include "config.h"
#include <stdio.h>
#include "timer0.h"
#include "servo.h"
#include "isr.h"
#include "sensor.h"
#include "button.h"
#include "lcd.h"
#include "bt.h"
#include "account.h"

/* ---- 可調整常數（時間單位都是 ms） ---- */
#define IDLE_TIMEOUT_MS     120000u /* CASH / ACCOUNT 2 分鐘沒操作 */
#define SELECT_TIMEOUT_MS   10000u  /* 選了商品沒按確認，10 秒清除選擇 */
#define ERROR_SHOW_MS       1500u   /* 錯誤訊息顯示時間 */
#define NOTICE_SHOW_MS      1500u   /* 一般提示（例如已存入帳戶）顯示時間 */

#define GAME_RESULT_MS      2500u   /* 遊戲結果顯示時間 */
#define GAME_GO_MS          2000u   /* GO 出現後多久沒擋就算太慢 */
#define CODE_LONG_MS        1000u   /* 擋住超過這個時間算「長」 */
#define CODE_SHORT_MS       400u    /* 擋住少於這個時間算「短」 */
#define CODE_GAP_MS         2000u   /* 兩下之間超過這個時間就重來 */
#define ADMIN_TIMEOUT_MS    60000u  /* 管理者模式 1 分鐘沒操作自動離開 */
#define ADMIN_SHOW_MS       3000u   /* 管理者模式查詢結果顯示時間 */

/* 商品資料，陣列索引 0~3 對應商品 1~4 */
static const unsigned int price[4] = {PRICE_ITEM1, PRICE_ITEM2, PRICE_ITEM3, PRICE_ITEM4};
static const unsigned char full_stock[4] = {3, 3, 5, 5};   /* 每格最多放幾個，補貨補到這個數量 */
static unsigned char stock[4] = {3, 3, 5, 5};      /* 目前庫存（斷電回到滿貨） */
static unsigned int sold[4];            /* 各商品賣出數量（斷電歸零） */

typedef enum { ST_IDLE, ST_CASH, ST_ACCOUNT, ST_SEND, ST_ADMIN } state_t;

static state_t  state;
static state_t  send_from;          /* 進入 SEND 前是 CASH 還是 ACCOUNT */
static unsigned int credit;             /* 機器上的現金額度，斷電即消失 */
static unsigned char  sel;                /* 目前選擇 1..4，0 = 沒選 */
static unsigned char  send_slot;          /* 正在出貨的貨道 0..3 */
static unsigned long last_action;        /* 最後一次操作時間（2 分鐘逾時用） */
static unsigned long sel_t0;             /* 選擇商品的時間（10 秒逾時用） */
static unsigned char  msg_active;         /* 正在顯示暫時訊息 */
static unsigned long msg_t0;             /* 暫時訊息開始時間 */
static unsigned int msg_ms;              /* 暫時訊息要顯示多久 */

/* 反應力小遊戲 */
static unsigned char game_pending;      /* 1 = 「Thank you」訊息結束後開始遊戲 */
static unsigned char game_phase;        /* 0 = 沒在玩，1 = 等 GO，2 = GO 已出現 */
static unsigned long game_t0;           /* phase 1：開始等待的時間；phase 2：GO 出現的時間 */
static unsigned int game_wait;          /* 等多久才出現 GO（每次不同） */
static unsigned int best_ms;            /* 最佳反應時間，0 = 開機後還沒有紀錄 */
static unsigned char send_free;         /* 1 = 這次出貨是破紀錄的獎品 */

/* 紅外線密碼「長長短」 */
static unsigned char beam_prev;         /* 上一圈光束有沒有被擋 */
static unsigned long beam_t0;           /* 光束上次改變的時間 */
static unsigned char code_step;         /* 已經輸入對幾下（0..2） */

/* 目前模式下可用的錢 */
static unsigned int available(void)
{
    return (state == ST_ACCOUNT) ? account_balance() : credit;
}

/* 依目前狀態畫 LCD 主畫面 */
static void draw_screen(void)
{
    char l1[17], l2[17];

    game_phase = 0;                     /* 畫主畫面就代表遊戲結束 */
    if (state == ST_SEND) {
        lcd_show("Dispensing...", "Please wait");
    } else if (state == ST_ADMIN) {
        lcd_show("1 Sales 2 Stock", "3 Account 4 Exit");
    } else if (state == ST_IDLE) {
        if (credit > 0) {
            sprintf(l2, "Credit $%u", credit);
            lcd_show("Insert coin", l2);
        } else {
            lcd_show("Insert coin", "or BT login");
        }
    } else if (sel != 0) {                                  /* CASH / ACCOUNT 已選商品 */
        sprintf(l1, "Item %u  $%u", sel, price[sel - 1]);
        lcd_show(l1, "Press OK");
    } else if (state == ST_CASH) {                          /* CASH 還沒選 */
        sprintf(l1, "Cash $%u", credit);
        lcd_show(l1, "Select item");
    } else {                                                /* ACCOUNT 還沒選 */
        sprintf(l1, "Account $%u", account_balance());
        lcd_show(l1, "Select item");
    }
}

/* 顯示暫時訊息 ms 毫秒，時間到自動回主畫面（不阻塞） */
static void show_temp(const char *l1, const char *l2, unsigned int ms)
{
    game_phase = 0;
    lcd_show(l1, l2);
    msg_active = 1;
    msg_t0 = millis();
    msg_ms = ms;
}

/* 切換狀態：清除選擇、重設計時並重畫 */
static void enter(state_t s)
{
    state = s;
    sel = 0;
    last_action = millis();
    msg_active = 0;
    game_pending = 0;
    code_step = 0;
    draw_screen();
}

/* 確認鍵：檢查庫存與金額，成功則扣款並出貨 */
static void try_buy(void)
{
    char l1[17], l2[17];

    if (stock[sel - 1] == 0) {
        sprintf(l1, "Item %u sold out", sel);
        sel = 0;
        show_temp(l1, "Choose another", ERROR_SHOW_MS);
        return;
    }
    if (available() < price[sel - 1]) {
        sprintf(l2, "Need $%u", price[sel - 1]);
        sel = 0;
        show_temp("Not enough money", l2, ERROR_SHOW_MS);
        return;
    }
    if (servo_busy(sel - 1)) {                  /* 正常不會發生：SEND 結束才回到這裡 */
        sel = 0;
        show_temp("Busy", "Try again", ERROR_SHOW_MS);
        return;
    }
    /* 先扣款，成功才出貨；servo 已確認不忙，servo_dispense 一定成功 */
    if (state == ST_ACCOUNT) {
        if (!account_deduct(price[sel - 1])) {
            sprintf(l2, "Need $%u", price[sel - 1]);
            sel = 0;
            show_temp("Not enough money", l2, ERROR_SHOW_MS);
            return;
        }
    } else {
        credit -= price[sel - 1];
    }
    (void)servo_dispense(sel - 1);
    send_slot = sel - 1;
    send_from = state;
    enter(ST_SEND);
}

/* 商品鍵 / 確認鍵處理（CASH、ACCOUNT 共用） */
static void handle_button(unsigned char b)
{
    if (b >= 1 && b <= 4) {
        sel = b;
        sel_t0 = last_action;
        draw_screen();
    } else if (b == 5 && sel != 0) {
        try_buy();
    }
}

/* 處理藍牙 BUY：bt.c 已經扣過款，這裡負責出貨；賣完或馬達忙就退款並回 REFUND。
 * 進入 ST_SEND 回傳 1。 */
static unsigned char handle_bt_purchase(void)
{
    char reply[24];
    unsigned char item = bt_buy_event();
    unsigned char sold_out;

    if (item == 0) return 0;
    last_action = millis();
    sold_out = (stock[item - 1] == 0);
    if (sold_out || !servo_dispense(item - 1)) {
        account_add(price[item - 1]);
        sprintf(reply, "REFUND,BAL=%u\r\n", account_balance());
        bt_send(reply);
        show_temp(sold_out ? "Sold out" : "Busy", "Refunded", ERROR_SHOW_MS);
        return 0;
    }
    send_slot = item - 1;
    send_from = ST_ACCOUNT;
    enter(ST_SEND);
    return 1;
}

/* 開始反應力小遊戲：隨機等 1.5～3.5 秒後出現 GO */
static void game_start(unsigned long now)
{
    game_phase = 1;
    game_t0 = now;
    game_wait = 1500u + (unsigned int)(now % 2000u);  /* 用當下時間當亂數 */
    lcd_show("Bonus game!", "Block beam on GO");
}

/* 遊戲進行中每圈呼叫；blocked = 光束有沒有被擋 */
static void game_run(unsigned char blocked, unsigned long now)
{
    char l1[17], l2[17];
    unsigned int t;

    if (game_phase == 1) {
        if (blocked) {                              /* GO 還沒出現就擋（包含手一直放著） */
            show_temp("Too early!", "Wait for GO", GAME_RESULT_MS);
        } else if (now - game_t0 >= game_wait) {
            game_phase = 2;
            game_t0 = now;
            lcd_show("      GO!", "");
        }
    } else if (game_phase == 2) {
        t = (unsigned int)(now - game_t0);
        if (blocked) {
            sprintf(l1, "Time %u.%02us", t / 1000u, (t % 1000u) / 10u);
            if (best_ms == 0 || t < best_ms) {      /* 破紀錄：第四道送一個商品 */
                best_ms = t;
                if (stock[3] > 0 && !servo_busy(3)) {
                    (void)servo_dispense(3);
                    send_slot = 3;
                    send_from = state;
                    send_free = 1;
                    enter(ST_SEND);
                    show_temp(l1, "Record! Free #4", GAME_RESULT_MS);
                    return;
                }
                sprintf(l2, "New record!");
            } else {
                sprintf(l2, "Best %u.%02us", best_ms / 1000u, (best_ms % 1000u) / 10u);
            }
            show_temp(l1, l2, GAME_RESULT_MS);
        } else if (t >= GAME_GO_MS) {
            show_temp("Too slow!", "", GAME_RESULT_MS);
        }
    }
}

/* 檢查紅外線密碼「長長短」，輸入完成回傳 1；allowed = 0 時只記錄光束狀態 */
static unsigned char code_check(unsigned char blocked, unsigned long now, unsigned char allowed)
{
    unsigned long len;
    unsigned char is_long, is_short;

    if (!allowed) code_step = 0;
    if (blocked == beam_prev) {
        if (!blocked && code_step > 0 && now - beam_t0 >= CODE_GAP_MS) code_step = 0;   /* 停太久 */
        return 0;
    }

    len = now - beam_t0;                /* 這次狀態維持了多久 */
    beam_prev = blocked;
    beam_t0 = now;
    if (!allowed || blocked) return 0;  /* 只在放開時判斷剛剛擋了多久 */

    is_long = (len >= CODE_LONG_MS);
    is_short = (len <= CODE_SHORT_MS);
    if (code_step < 2) {                /* 第 1、2 下要長 */
        if (is_long) code_step++;
        else code_step = 0;
    } else {                            /* 第 3 下要短 */
        if (is_short) {
            code_step = 0;
            return 1;
        }
        if (!is_long) code_step = 0;    /* 長長長：最後兩下還是「長長」，繼續等短 */
    }
    return 0;
}

/* 管理者模式的按鈕 */
static void admin_button(unsigned char b)
{
    char l1[17], l2[17];

    if (b == 1) {
        sprintf(l1, "Sold 1:%u 2:%u", sold[0], sold[1]);
        sprintf(l2, "     3:%u 4:%u", sold[2], sold[3]);
        show_temp(l1, l2, ADMIN_SHOW_MS);
    } else if (b == 2) {
        stock[0] = full_stock[0];
        stock[1] = full_stock[1];
        stock[2] = full_stock[2];
        stock[3] = full_stock[3];
        show_temp("Restocked", "Stock 3/3/5/5", ADMIN_SHOW_MS);
    } else if (b == 3) {
        sprintf(l2, "%u / %u", account_count(), ACC_MAX_ACCOUNTS);
        show_temp("Accounts", l2, ADMIN_SHOW_MS);
    } else if (b == 4) {
        enter(ST_IDLE);                 /* credit 保留 */
        show_temp("Admin mode", "Bye", NOTICE_SHOW_MS);
    }
}

/* 出貨中回傳 1；給 bt 模組回覆 BUSY 用（bt.c 以 extern 宣告後呼叫） */
unsigned char machine_is_busy(void)
{
    return state == ST_SEND;
}

/* 主程式：初始化所有模組後執行狀態機 */
void main(void)
{
    board_init();
    timer0_init();
    servo_init();
    sensor_init();
    buttons_init();
    lcd_init();
    bt_init();
    interrupts_enable();

    credit = 0;
    enter(ST_IDLE);

    while (1) {
        unsigned long now;
        unsigned char coins, btn, blocked;

        servo_update();
        bt_task();
        now = millis();

        /* 暫時訊息到時間就回主畫面 */
        if (msg_active && now - msg_t0 >= msg_ms) {
            msg_active = 0;
            if (game_pending) {
                game_pending = 0;
                game_start(now);
            } else {
                draw_screen();
            }
        }

        /* SEND 期間不讀硬幣、按鈕、藍牙事件：留到出貨完成後再處理 */
        if (state == ST_SEND) {
            if (!servo_is_busy()) {
                if (stock[send_slot] > 0) stock[send_slot]--;
                if (!send_free) sold[send_slot]++;      /* 獎品不算賣出 */
                if (send_from == ST_ACCOUNT) enter(ST_ACCOUNT);
                else enter(credit > 0 ? ST_CASH : ST_IDLE);
                show_temp("Thank you!", "Take your item", NOTICE_SHOW_MS);
                if (!send_free) game_pending = 1;       /* 買的才玩遊戲，獎品不再玩 */
                send_free = 0;
            }
            continue;
        }

        coins = sensor_coin_take();
        btn = read_button();

        /* 紅外線：小遊戲、待機時的密碼 */
        blocked = sensor_beam_blocked();
        if (game_phase) game_run(blocked, now);
        if (code_check(blocked, now, state == ST_IDLE && !msg_active && !game_phase)) {
            enter(ST_ADMIN);
        }

        if (msg_active) btn = 0;     /* 顯示訊息時不理會按鈕 */
        if (state != ST_ACCOUNT) (void)bt_logout_event();   /* 丟掉未登入時的舊登出事件 */

        switch (state) {
        case ST_IDLE:
            if (bt_login_event()) {
                enter(ST_ACCOUNT);
                account_add(credit);
                credit = 0;
                show_temp("Login OK", "", NOTICE_SHOW_MS);
            } else if (coins) {
                credit += (unsigned int)coins * 10u;   /* 只收 10 元硬幣，一枚 = $10 */
                enter(ST_CASH);
            } else if (btn != 0 && credit > 0) {
                enter(ST_CASH);             /* 用留下的額度繼續買；這次按鍵不算選擇 */
            }
            break;

        case ST_CASH:
            if (bt_login_event()) {
                char l2[17];
                sprintf(l2, "Saved $%u", credit);
                account_add(credit);
                credit = 0;
                enter(ST_ACCOUNT);
                show_temp("Login OK", l2, NOTICE_SHOW_MS);
                break;
            }
            if (coins) {
                credit += (unsigned int)coins * 10u;
                last_action = now;
                if (!msg_active) draw_screen();
            }
            if (btn != 0) {
                last_action = now;
                handle_button(btn);
            }
            if (state != ST_CASH) break;    /* 已進入 SEND */
            if (sel != 0 && now - sel_t0 >= SELECT_TIMEOUT_MS) {
                sel = 0;
                draw_screen();
            }
            if (now - last_action >= IDLE_TIMEOUT_MS) {
                enter(ST_IDLE);             /* credit 保留 */
            }
            break;

        case ST_ACCOUNT:
            (void)bt_login_event();         /* 已登入：丟掉重複的登入事件 */
            if (handle_bt_purchase()) break;
            if (bt_balance_event()) {
                last_action = now;
                if (!msg_active) draw_screen();
            }
            if (bt_logout_event() || now - last_action >= IDLE_TIMEOUT_MS) {
                account_logout();
                enter(ST_IDLE);
                show_temp("Logged out", "", NOTICE_SHOW_MS);
                break;
            }
            if (coins) {
                account_add((unsigned int)coins * 10u);
                last_action = now;
                if (!msg_active) draw_screen();
            }
            if (btn != 0) {
                last_action = now;
                handle_button(btn);
            }
            if (state != ST_ACCOUNT) break;
            if (sel != 0 && now - sel_t0 >= SELECT_TIMEOUT_MS) {
                sel = 0;
                draw_screen();
            }
            break;

        case ST_ADMIN:
            if (bt_login_event()) {         /* 有人用藍牙登入：離開管理者模式 */
                account_add(credit);
                credit = 0;
                enter(ST_ACCOUNT);
                show_temp("Login OK", "", NOTICE_SHOW_MS);
                break;
            }
            if (coins) credit += (unsigned int)coins * 10u;     /* 先存著，離開後可以用 */
            if (btn != 0) {
                last_action = now;
                admin_button(btn);
            }
            if (state == ST_ADMIN && now - last_action >= ADMIN_TIMEOUT_MS) {
                enter(ST_IDLE);
            }
            break;

        default:
            break;
        }
    }
}
