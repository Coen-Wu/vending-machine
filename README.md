# vending-machine

以 PIC18F4520 控制的四貨道販賣機韌體，用 C 語言撰寫，以 MPLAB X 和 XC8 編譯。

- 投幣購買：紅外線感測器偵測硬幣，每枚 10 元
- 帳戶購買：用藍牙登入，以帳戶餘額付款（開發中）
- 4 顆伺服馬達控制貨道閘門，LCD 1602 顯示操作畫面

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
- 投幣後再登入，額度會存入帳戶。如果已經回到待機畫面才登入，額度會留在機器上。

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
| RB2~RB5 | 商品鍵 1~4，外接電阻，按下為低電位 |
| RA4 | 確認鍵，外接電阻，按下為低電位 |
| RC0~RC3 | 貨道 1~4 的伺服馬達訊號 |
| RC6、RC7 | HM-10 藍牙（UART，9600 8N1） |
| RD0~RD3 | LCD 的 D4~D7 |
| RD4、RD5 | LCD 的 RS、E；RW 接 GND |

伺服馬達要用獨立的 5V 供電，並且和 PIC 共地。PIC 使用內部 8 MHz 振盪器，不需要外接石英晶體。

## 編譯與燒錄

需要 MPLAB X、XC8 v4.00 和 PICkit 4。

1. 在 MPLAB X 開啟 `vending_machine.X`。
2. 按 Make and Program Device 編譯並燒錄。

只想在 macOS 上確認能不能編譯，可以用 [AGENTS.md](AGENTS.md) 裡的指令。

### 調整貨道閘門

`servo_test.X` 是獨立的測試程式。修改 `main.c` 最上面的參數後燒錄，觀察閘門動作，再把調好的數值手動填回 `vending_machine.X/servo.h`。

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
| `servo_test.X/` | 調整閘門用的測試程式 |
| `test/` | 單元測試，使用 [Unity](https://github.com/ThrowTheSwitch/Unity) |
| `openspec/` | 變更的提案、設計和工作清單 |
| `AGENTS.md` | 架構說明和開發規範 |

修改韌體邏輯前請先寫測試，做法和 commit 格式請看 [AGENTS.md](AGENTS.md)。

## 目前進度

- [x] 投幣、選購、出貨、LCD、按鈕
- [ ] 藍牙登入（`bt.c` 還是空的，目前無法登入）
- [ ] 帳戶存入 EEPROM（`account.c` 目前把餘額放在 RAM）
