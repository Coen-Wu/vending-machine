/*
 * machine.c - 販賣機狀態機：整台機器的流程都在這裡
 *
 * main.c 初始化完硬體後，主迴圈不停呼叫 machine_step()，一次呼叫就是主迴圈的一圈。
 * 這裡讀投幣、按鈕、遮斷器和藍牙事件，決定要扣款、出貨或顯示什麼；
 * 各周邊模組只提供 init 和輪詢用的函式，不會反過來呼叫這裡（bt.c 的 machine_is_busy() 例外）。
 *
 * 五個狀態：
 *   ST_IDLE    : 待機，還沒投幣也沒登入（可能有上一個人留下的 credit）
 *   ST_CASH    : 現金模式，用機器上的 credit 選商品
 *   ST_ACCOUNT : 帳戶模式（藍牙已登入），用帳戶餘額選商品
 *   ST_SEND    : 已扣款，馬達出貨中
 *   ST_ADMIN   : 管理者模式，待機時用手擋遮斷器「長、長、短」進入
 *
 * 買完一個商品後有反應力小遊戲，破紀錄就從第 4 道免費送一個，不動任何人的錢。
 *
 * 操作：商品鍵 1-4 選商品（可改選），確認鍵送出。沒有取消、沒有退幣。
 * 錢的規則：每枚硬幣 $10；現金額度 credit 放在 RAM，回到待機也保留，登入時整筆存進帳戶；
 *   先扣款再出貨，出貨完成才扣庫存；藍牙 BUY 在 bt.c 已扣款，這裡一定要出貨或退款。
 * 全部非阻塞，計時一律用 millis()。
 */
#include "config.h"
#include <stdio.h>
#include "machine.h"
#include "timer0.h"
#include "servo.h"
#include "sensor.h"
#include "button.h"
#include "lcd.h"
#include "bt.h"
#include "account.h"

static const unsigned char stock_full[4] = {3, 3, 5, 5};   /* 開機時每個貨道的庫存 */
#define PRIZE_SLOT 3                /* 獎品從第 4 道出 */
static const unsigned int price[4] = {PRICE_ITEM1, PRICE_ITEM2, PRICE_ITEM3, PRICE_ITEM4};
static unsigned char stock[4];      /* 由 machine_init() 補滿 */
static unsigned int sold[4];        /* 開機後各商品賣出幾個，斷電歸零 */

#define SOLD_MAX 999u               /* 三位數，LCD 一行才放得下兩個商品 */

typedef enum { ST_IDLE, ST_CASH, ST_ACCOUNT, ST_SEND, ST_ADMIN } state_t;

static state_t  state;
static state_t  send_from;          /* 進入 SEND 前的狀態 */
static unsigned char send_free;     /* 1 = 這次出的是小遊戲的獎品 */
static unsigned char prize_waiting; /* 獎品還沒出貨：2 = 新紀錄在閃，1 = 停在獎品畫面，0 = 開始出貨了 */
static unsigned int credit;             /* 機器上的現金額度，斷電即消失 */
static unsigned char  sel;                /* 目前選擇 1..4，0 = 沒選 */
static unsigned char  send_slot;       /* 正在出貨的貨道 0..3 */
static unsigned long last_action;        /* 最後一次操作時間（2 分鐘逾時用） */
static unsigned long sel_t0;             /* 選擇商品的時間（10 秒逾時用） */
static unsigned char  msg_active;         /* 正在顯示暫時訊息 */
static unsigned long msg_t0;             /* 暫時訊息開始顯示的時間 */
static unsigned int msg_ms;              /* 暫時訊息要顯示多久 */
static unsigned char blink;              /* 新紀錄的訊息正在閃：1 = 亮，2 = 暗，0 = 沒有在閃 */
static unsigned long blink_t0;           /* 上次亮暗切換的時間 */

/* 進入管理者模式的手勢 */
static unsigned char beam_prev;          /* 上一圈有沒有被擋 */
static unsigned long beam_t0;            /* 上次擋住或放開的時間 */
static unsigned char beam_counts;        /* 1 = 這一下是在待機畫面開始的，才算數 */
static unsigned char beam_step;          /* 已經擋對幾下「長」（0..2） */

/* 反應力小遊戲：疊在 IDLE / CASH / ACCOUNT 上面，不是另一個狀態，投幣、按鈕、登入照常處理 */
typedef enum {
    GAME_OFF,
    GAME_PENDING,                        /* Thank you! 還在顯示，消失後開始 */
    GAME_WAIT,                           /* 等 GO 出現 */
    GAME_GO                              /* GO 已出現，正在計時 */
} game_t;
static game_t game;
static unsigned long game_t0;            /* 這個階段開始的時間 */
static unsigned int game_wait;           /* 這次等多久才出現 GO */
static unsigned int best_ms;             /* 開機後的最佳反應時間；還沒有紀錄時是 GAME_GO_MS，第一次一定破紀錄 */

/* 目前模式下可用的錢 */
static unsigned int available(void)
{
    return (state == ST_ACCOUNT) ? account_balance() : credit;
}

/* 依目前狀態畫 LCD 主畫面；客人的操作都會重畫，所以也在這裡結束遊戲 */
static void draw_screen(void)
{
    char l1[17], l2[17];

    game = GAME_OFF;
    blink = 0;
    if (state == ST_SEND && send_free) {
        lcd_show("Enjoy Item #4", "for Free!");
    } else if (state == ST_SEND) {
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

/* 顯示暫時訊息 ms 毫秒，時間到自動回主畫面（不阻塞）；也會結束遊戲 */
static void show_temp(const char *l1, const char *l2, unsigned int ms)
{
    game = GAME_OFF;
    blink = 0;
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

/*
 * 把剛偵測到的硬幣記下來。要在處理登入、登出、購買之前做，那些分支才不會把硬幣漏掉。
 * 帳戶模式存進帳戶，其他時候（和帳戶收不下時）留在機器上；
 * 待機時就算已經有登入在等，也先放機器上，登入時再整筆存進去。
 */
static void credit_coins(unsigned char coins, unsigned long now)
{
    unsigned int value = (unsigned int)coins * 10u;
    unsigned char stored = (state == ST_ACCOUNT) && account_add(value);

    if (!stored) credit += value;
    if (state == ST_IDLE) return;               /* 待機由 enter() 重畫 */
    last_action = now;
    if (state == ST_ACCOUNT && !stored) {
        char l2[17];
        sprintf(l2, "Credit $%u", credit);
        show_temp("Account full", l2, NOTICE_SHOW_MS);
    } else if (!msg_active) {
        draw_screen();
    }
}

/* 登入：機器上的額度整筆存進帳戶，裝不下就全部留著。沒有額度時 account_add() 也回傳 0，要先分開 */
static void login_with_credit(void)
{
    char l2[17] = "";

    if (credit > 0) {
        if (account_add(credit)) {
            sprintf(l2, "Saved $%u", credit);
            credit = 0;
        } else {
            sprintf(l2, "Account full");
        }
    }
    enter(ST_ACCOUNT);
    show_temp("Login OK", l2, NOTICE_SHOW_MS);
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

/* 處理藍牙 BUY：bt.c 已經扣款，這裡出貨；賣完或貨道忙碌就退款並回覆 REFUND,BAL=<n>。進入 SEND 回傳 1 */
static unsigned char handle_bt_purchase(void)
{
    char reply[24];
    unsigned char item = bt_buy_event();
    unsigned char sold_out;

    if (item == 0) return 0;
    last_action = millis();
    sold_out = (stock[item - 1] == 0);
    if (sold_out || !servo_dispense(item - 1)) {
        if (!account_add(price[item - 1])) credit += price[item - 1];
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

/* 開始遊戲。開始的時間取決於客人按鍵的那一毫秒，所以猜不到 GO 什麼時候出現 */
static void game_start(unsigned long now)
{
    lcd_show("Bonus game!", "Block beam on GO");
    game = GAME_WAIT;
    game_t0 = now;
    game_wait = GAME_WAIT_MIN_MS + (unsigned int)(now % (GAME_WAIT_MAX_MS - GAME_WAIT_MIN_MS));
}

/* 新紀錄訊息的第二行，剛好 16 字 */
static void record_text(char *l2)
{
    sprintf(l2, "New Record %u.%02us", best_ms / 1000u, (best_ms % 1000u) / 10u);
}

/* 新紀錄的訊息，兩行一起閃，時間到跟其他暫時訊息一樣結束 */
static void show_record(void)
{
    char l2[17];

    record_text(l2);
    show_temp("Congratulations!", l2, PRIZE_BLINK_MS * (PRIZE_BLINKS - 1u) + RECORD_HOLD_MS);
    blink = 1;
    blink_t0 = msg_t0;
}

/* 新紀錄的訊息顯示時每圈呼叫，時間到就切換亮暗 */
static void blink_step(unsigned long now)
{
    char l2[17];

    if (now - blink_t0 < PRIZE_BLINK_MS) return;
    blink_t0 += PRIZE_BLINK_MS;
    if (blink == 1) {
        blink = 2;
        lcd_show("", "");
    } else {
        /* 最後一次亮起就不再閃，停到訊息結束 */
        blink = (blink_t0 - msg_t0 < PRIZE_BLINK_MS * (PRIZE_BLINKS - 1u));
        record_text(l2);
        lcd_show("Congratulations!", l2);
    }
}

/* 擋到光束了，反應時間 t 毫秒 */
static void game_result(unsigned int t)
{
    char l1[17], l2[17];

    sprintf(l1, "Time %u.%02us", t / 1000u, (t % 1000u) / 10u);
    if (t >= best_ms) {
        sprintf(l2, "Best %u.%02us", best_ms / 1000u, (best_ms % 1000u) / 10u);
        show_temp(l1, l2, GAME_RESULT_MS);
        return;
    }
    best_ms = t;
    if (stock[PRIZE_SLOT] == 0 || servo_busy(PRIZE_SLOT)) {
        show_record();
        return;
    }
    send_slot = PRIZE_SLOT;
    send_from = state;
    send_free = 1;
    enter(ST_SEND);                         /* 先進 SEND，閃爍時才不會被別的操作打斷 */
    prize_waiting = 2;
    show_record();
}

/* 遊戲的一圈。在處理完客人的操作之後才呼叫，所以同時發生時客人優先 */
static void game_step(unsigned char blocked, unsigned long now)
{
    if (game == GAME_WAIT) {
        if (blocked) {                          /* 包括手一直放在感測器前面 */
            show_temp("Too early!", "Wait for GO", GAME_RESULT_MS);
        } else if (now - game_t0 >= game_wait) {
            lcd_show("      GO!", "");
            game = GAME_GO;
            game_t0 = now;
        }
    } else if (game == GAME_GO) {
        if (now - game_t0 >= GAME_GO_MS) {
            show_temp("Too slow!", "", GAME_RESULT_MS);
        } else if (blocked) {
            game_result((unsigned int)(now - game_t0));
        }
    }
}

/*
 * 看遮斷器的手勢，完成「長、長、短」時回傳 1。一下的長短等放開才知道。
 * blocked = 光束有沒有被擋，ready = 正在顯示待機畫面；不是的話從頭來，之前開始的那一下也不算。
 */
static unsigned char admin_pattern(unsigned char blocked, unsigned char ready, unsigned long now)
{
    unsigned long len = now - beam_t0;          /* 目前這一下或空檔已經多久 */

    if (!ready) {
        beam_step = 0;
        beam_counts = 0;
        beam_prev = blocked;
        return 0;
    }
    if (!beam_prev && len >= BEAM_GAP_MS) beam_step = 0;    /* 停太久 */
    if (blocked == beam_prev) return 0;

    beam_prev = blocked;
    beam_t0 = now;
    if (blocked) {
        beam_counts = 1;
        return 0;
    }
    if (!beam_counts) return 0;
    if (beam_step < 2) {
        if (len >= BEAM_LONG_MS) beam_step++;
        else beam_step = 0;
        return 0;
    }
    beam_step = 0;
    return len <= BEAM_SHORT_MS;
}

/* 庫存數字補到滿；機器不知道貨道裡實際有幾個 */
static void fill_stock(void)
{
    unsigned char i;
    for (i = 0; i < 4; i++) stock[i] = stock_full[i];
}

/* 管理者選單的按鈕 */
static void admin_button(unsigned char b)
{
    char l1[17], l2[17];

    if (b == 1) {
        sprintf(l1, "Sold 1:%u 2:%u", sold[0], sold[1]);
        sprintf(l2, "     3:%u 4:%u", sold[2], sold[3]);
        show_temp(l1, l2, ADMIN_SHOW_MS);
    } else if (b == 2) {
        fill_stock();
        sprintf(l2, "Stock %u/%u/%u/%u", stock[0], stock[1], stock[2], stock[3]);
        show_temp("Restocked", l2, ADMIN_SHOW_MS);
    } else if (b == 3) {
        sprintf(l2, "%u / %u", account_count(), ACC_MAX_ACCOUNTS);
        show_temp("Accounts", l2, ADMIN_SHOW_MS);
    } else if (b == 4) {
        enter(ST_IDLE);                         /* credit 保留 */
        show_temp("Admin mode", "Bye", NOTICE_SHOW_MS);
    }
}

/* 出貨中回傳 1；給 bt 模組回覆 BUSY 用（bt.c 以 extern 宣告後呼叫） */
unsigned char machine_is_busy(void)
{
    return state == ST_SEND;
}

/* 回到剛開機的狀態：沒有額度、庫存補滿、待機 */
void machine_init(void)
{
    unsigned char i;
    fill_stock();
    for (i = 0; i < 4; i++) sold[i] = 0;
    credit = 0;
    send_free = prize_waiting = 0;
    best_ms = GAME_GO_MS;
    beam_prev = beam_counts = beam_step = 0;
    enter(ST_IDLE);
}

/* 主迴圈的一圈：推進出貨和藍牙，處理暫時訊息，再依目前狀態處理投幣、按鈕、遮斷器和藍牙事件 */
void machine_step(void)
{
    unsigned long now;
    unsigned char coins, btn, blocked, pattern;

    servo_update();
    bt_task();
    now = millis();

    /* 暫時訊息到時間就回主畫面；買完的 Thank you! 之後是遊戲 */
    if (msg_active && now - msg_t0 >= msg_ms) {
        msg_active = 0;
        if (game == GAME_PENDING) game_start(now);
        else draw_screen();
    }
    if (blink) blink_step(now);

    /* SEND 期間不讀硬幣、按鈕、藍牙事件：留到出貨完成後再處理 */
    if (state == ST_SEND) {
        if (prize_waiting) {
            if (!msg_active) {
                prize_waiting--;
                if (prize_waiting) show_temp("Enjoy Item #4", "for Free!", PRIZE_HOLD_MS);
                else (void)servo_dispense(PRIZE_SLOT);  /* 得獎時確認過不忙，SEND 中也沒有別人會用 */
            }
        } else if (!servo_is_busy()) {
            if (stock[send_slot] > 0) stock[send_slot]--;
            if (!send_free && sold[send_slot] < SOLD_MAX) sold[send_slot]++;
            if (send_from == ST_ACCOUNT) enter(ST_ACCOUNT);
            else enter(credit > 0 ? ST_CASH : ST_IDLE);
            show_temp("Thank you!", "Take your item", NOTICE_SHOW_MS);
            if (!send_free) game = GAME_PENDING;    /* 獎品不再玩一次 */
            send_free = 0;
        }
        return;
    }

    coins = sensor_coin_take();
    if (coins) credit_coins(coins, now);
    btn = read_button();
    if (msg_active) btn = 0;     /* 顯示訊息時不理會按鈕 */
    blocked = sensor_beam_blocked();
    pattern = admin_pattern(blocked, state == ST_IDLE && !msg_active && game == GAME_OFF, now);

    /* 登入事件只表示「有新的登入」，現在是不是還登入要問 account：手機可能在出貨中登入又斷線 */
    switch (state) {
    case ST_IDLE:
        if (bt_login_event() && account_is_logged_in()) {
            login_with_credit();
        } else if (coins) {
            enter(ST_CASH);
        } else if (btn != 0) {
            if (credit > 0) enter(ST_CASH);     /* 用留下的額度繼續買；這次按鍵不算選擇 */
        } else if (pattern) {
            enter(ST_ADMIN);
        }
        break;

    case ST_CASH:
        if (bt_login_event() && account_is_logged_in()) {
            login_with_credit();
            break;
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
        if (bt_login_event()) {         /* 可能換人了，不留上一個人選的商品和遊戲；畫面由同時來的餘額事件重畫 */
            sel = 0;
            game = GAME_OFF;
        }
        if (handle_bt_purchase()) break;
        if (bt_balance_event()) {
            last_action = now;
            if (!msg_active) draw_screen();
        }
        if (!account_is_logged_in() || now - last_action >= IDLE_TIMEOUT_MS) {
            account_logout();
            enter(ST_IDLE);
            show_temp("Logged out", "", NOTICE_SHOW_MS);
            break;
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
        if (bt_login_event() && account_is_logged_in()) {
            login_with_credit();        /* 客人優先：離開管理者模式 */
            break;
        }
        if (btn != 0) {
            last_action = now;
            admin_button(btn);
        }
        if (state == ST_ADMIN && now - last_action >= ADMIN_TIMEOUT_MS) {
            enter(ST_IDLE);             /* credit 保留 */
        }
        break;

    default:
        break;
    }

    game_step(blocked, now);
}
