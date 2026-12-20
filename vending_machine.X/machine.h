/*
 * machine.h - 販賣機狀態機：投幣、選商品、付款、出貨、登入登出、小遊戲、管理者模式
 *
 * 對外只有三個函式；下面的常數是可以依現場調整的時間（毫秒）。
 * 狀態和流程的說明在 machine.c 開頭。
 */
#ifndef MACHINE_H
#define MACHINE_H

/* ---- 可調整常數 ---- */
#define IDLE_TIMEOUT_MS     120000u /* CASH / ACCOUNT 2 分鐘沒操作 */
#define SELECT_TIMEOUT_MS   10000u  /* 選了商品沒按確認，10 秒清除選擇 */
#define ERROR_SHOW_MS       1500u   /* 錯誤訊息顯示時間 */
#define NOTICE_SHOW_MS      1500u   /* 一般提示（例如已存入帳戶）顯示時間 */
#define BEAM_LONG_MS        1000u   /* 進入管理者模式的手勢：擋住這麼久以上算「長」 */
#define BEAM_SHORT_MS       400u    /* 擋住這麼久以下算「短」 */
#define BEAM_GAP_MS         2000u   /* 兩下之間隔這麼久就要重來 */
#define ADMIN_TIMEOUT_MS    60000u  /* 管理者模式 1 分鐘沒操作 */
#define ADMIN_SHOW_MS       3000u   /* 管理者模式的查詢結果顯示時間 */
#define GAME_WAIT_MIN_MS    1500u   /* 小遊戲開始後，最快多久出現 GO */
#define GAME_WAIT_MAX_MS    3500u   /* 最慢多久出現 GO */
#define GAME_GO_MS          2000u   /* GO 出現後多久沒擋就算太慢 */
#define GAME_RESULT_MS      2500u   /* 小遊戲結果顯示時間 */
#define PRIZE_BLINK_MS      300u    /* 新紀錄的訊息閃爍：亮或暗各多久 */
#define PRIZE_BLINKS        7u      /* 亮暗共幾次，奇數，最後停在亮 */
#define RECORD_HOLD_MS      1500u   /* 最後一次亮起後停多久 */
#define PRIZE_HOLD_MS       1500u   /* 新紀錄的訊息結束後，獎品畫面停多久才出貨 */

/* 回到剛開機的狀態並畫出待機畫面
 * 要在所有模組初始化和 interrupts_enable() 之後呼叫，因為會用到 millis() */
void machine_init(void);
/* 跑一圈狀態機，不阻塞；主迴圈要不停呼叫 */
void machine_step(void);
/* 出貨中回傳 1；給 bt 模組回覆 BUSY 用 */
unsigned char machine_is_busy(void);

#endif
