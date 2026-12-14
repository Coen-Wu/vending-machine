# vending-machine

以 PIC18F4520 控制的四貨道販賣機韌體，用 C 語言撰寫，以 MPLAB X 和 XC8 編譯。

- 投幣購買：紅外線感測器偵測硬幣，每枚 10 元
- 帳戶購買：用手機藍牙註冊、登入，以帳戶餘額付款，斷電後餘額仍保留
- 每條貨道有前、後兩道擋門，共 8 顆伺服馬達，一次只放出一個商品
- LCD 1602 顯示操作畫面

## 使用方式

1. 投幣，或用藍牙登入。
2. 按商品鍵 1~4 選商品，按確認鍵前可以改選。
3. 按確認鍵付款並出貨。

| 商品 | 價格 | 開機時庫存 |
|---|---|---|
| 1、2 | $10 | 各 5 個 |
| 3、4 | $20 | 各 5 個 |

- 沒有取消和退幣。剩下的額度會留在機器上，可以繼續買，斷電就消失。
- 選了商品 10 秒沒按確認，會清除選擇。
- 2 分鐘沒操作會回到待機畫面；已登入的話會自動登出。
- 登入時，機器上剩下的額度會存入帳戶。帳戶只能用投幣加值。

### 手機藍牙指令

每個指令一行，以換行結尾，不分大小寫：

| 指令 | 用途 |
|---|---|
| `REG,名稱,PIN` | 註冊並登入。名稱 1~8 個英數字，PIN 4 個數字，最多 8 個帳戶 |
| `LOGIN,名稱,PIN` | 登入 |
| `BUY,商品` | 購買商品 1~4，直接扣款出貨；無法出貨時自動退回帳戶 |
| `BAL` | 查詢餘額 |
| `LOGOUT` | 登出；手機斷線也會自動登出 |

回覆格式寫在 `vending_machine.X/bt.h`。

### 狀態圖

```mermaid
stateDiagram-v2
    state "待機 IDLE" as IDLE
    state "現金模式 CASH" as CASH
    state "帳戶模式 ACCOUNT" as ACCOUNT
    state "出貨中 SEND" as SEND

    [*] --> IDLE
    IDLE --> CASH : 投幣
    IDLE --> ACCOUNT : 登入
    CASH --> ACCOUNT : 登入，額度存入
    CASH --> IDLE : 逾時
    ACCOUNT --> IDLE : 登出／逾時
    CASH --> SEND : 付款
    ACCOUNT --> SEND : 付款
    SEND --> CASH : 完成，還有額度
    SEND --> IDLE : 完成，額度用完
    SEND --> ACCOUNT : 完成
```

- 「逾時」是 2 分鐘沒操作。現金模式逾時後額度會保留，在待機畫面按任意按鈕可以回到現金模式。
- 餘額不足或售完時不會扣款，留在原本的模式。
- 出貨完成後會回到付款前的模式；現金額度用完則回到待機。

## 接線

| 腳位 | 用途 |
|---|---|
| RB0 | 投幣紅外線感測器，偵測到硬幣時為低電位 |
| RB1 | 保留給出貨感測器，尚未使用 |
| RB2~RB5 | 商品鍵 1~4，三腳按鈕模組，按下為高電位 |
| RA4 | 確認鍵，三腳按鈕模組，按下為高電位 |
| RC0~RC3 | 貨道 1~4 的前擋門（下面）馬達訊號 |
| RA0~RA3 | 貨道 1~4 的後擋門（上面）馬達訊號 |
| RC6、RC7 | HM-10 藍牙（UART，9600 8N1） |
| RD0~RD3 | LCD 的 D4~D7 |
| RD4、RD5 | LCD 的 RS、E；RW 接 GND |

伺服馬達要用獨立的 5V 供電，並且和 PIC 共地。PIC 使用內部 8 MHz 振盪器，不需要外接石英晶體。

## 編譯與燒錄

需要 MPLAB X、XC8 v4.00 和 PICkit 4。

1. 在 MPLAB X 開啟 `vending_machine.X`。
2. 按 Make and Program Device 編譯並燒錄。

只想在 macOS 上確認能不能編譯，可以用 [AGENTS.md](AGENTS.md) 裡的指令。

### 出貨過程與擋門調整

開機時 8 顆馬達每 0.5 秒啟動一顆，避免同時轉動太耗電。全部啟動前（約 4 秒）不能出貨，會顯示「Busy」。

平常前擋門停在 CLOSED，後擋門停在 OPEN。出貨時：

1. 前擋門轉到 OPEN，商品滑出。
2. 前擋門轉回 CLOSED。
3. 後擋門轉到 CLOSED。
4. 後擋門轉回 OPEN。

`servo_test.X` 是獨立的測試程式。修改 `main.c` 最上面的參數後燒錄，觀察擋門動作，再把調好的數值手動填回 `vending_machine.X`：每顆馬達的脈寬在 `servo.c`，每一步的等待時間在 `servo.h`。注意：`servo_test.X` 目前的出貨順序、後擋門脈寬和時間還是舊的，跟 `servo.c` 不同。

## 測試

單元測試在電腦上執行，不需要板子和 XC8，但需要 `make` 和 C 編譯器：

```bash
make -C test                # 全部測試
make -C test test_machine   # 只跑一支
```

實際時序、中斷和接線仍然要在板子上確認。

## 專案結構

| 路徑 | 內容 |
|---|---|
| `vending_machine.X/` | 販賣機韌體。`main.c` 初始化硬體，`machine.c` 是狀態機，其他檔案各負責一個周邊 |
| `servo_test.X/` | 調整擋門用的測試程式 |
| `test/` | 單元測試，使用 [Unity](https://github.com/ThrowTheSwitch/Unity) |
| `openspec/` | 變更的提案、設計和工作清單 |
| `AGENTS.md` | 架構說明和開發規範 |

修改韌體邏輯前請先寫測試，做法和 commit 格式請看 [AGENTS.md](AGENTS.md)。

## 目前進度

- [x] 投幣、選購、出貨、LCD、按鈕
- [x] 帳戶存入 EEPROM，斷電後保留餘額
- [x] 藍牙註冊、登入和購買
