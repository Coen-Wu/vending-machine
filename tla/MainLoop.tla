----------------------------- MODULE MainLoop -----------------------------
(***************************************************************************)
(* machine.c: one action per piece of machine_step().  Timeouts may fire   *)
(* at any moment and any button may be pressed in any iteration.           *)
(***************************************************************************)
EXTENDS Bluetooth, CoinSensor, Servo

OkButton  == 9
Available == IF state = "ACCOUNT" THEN Balance ELSE credit

GoTo(label) == pc' = label
Enter(s)    == state' = s /\ sel' = 0

LoopStart ==
    /\ pc = "Loop" /\ GoTo("BtTask")
    /\ btn' = 0 /\ gotCoin' = FALSE     \* dead here; keeps the state space small
    /\ UNCHANGED <<mainVars, coins, accountVars, eventVars, phoneVars, coinVars, servoVars>>

SendMode ==                             \* if (state == ST_SEND) ... continue;
    /\ pc = "Send"
    /\ IF state # "SEND" THEN GoTo("Take") /\ UNCHANGED <<state, sel, stock>>
       ELSE /\ GoTo("Loop")
            /\ IF servoBusy THEN UNCHANGED <<state, sel, stock>>
               ELSE /\ stock' = [stock EXCEPT ![slot] = IF @ > 0 THEN @ - 1 ELSE 0]
                    /\ Enter(IF sendFrom = "ACCOUNT" THEN "ACCOUNT"
                             ELSE IF credit > 0 THEN "CASH" ELSE "IDLE")
    /\ UNCHANGED <<sendFrom, credit, slot, sold, newSessionKilled, iterVars, accountVars,
                   eventVars, phoneVars, coinVars, servoVars>>

ReadInputs ==                           \* sensor_coin_take(), read_button()
    /\ pc = "Take" /\ GoTo("CoinsFirst")
    /\ TakeCoins
    /\ btn' \in {0, OkButton} \cup Items
    /\ logoutEv' = (logoutEv /\ state = "ACCOUNT")
    /\ UNCHANGED <<mainVars, accountVars, loginEv, buyEv, buyer, phoneVars, servoVars>>

CoinsFirst ==                           \* only does something with Fix("coins")
    /\ pc = "CoinsFirst" /\ GoTo("Switch")
    /\ IF Fix("coins") /\ coins > 0
       THEN /\ coins' = 0
            /\ IF CanAdd(coins) THEN Add(coins) /\ UNCHANGED credit
               ELSE credit' = credit + coins /\ UNCHANGED bal
       ELSE UNCHANGED <<coins, bal, credit>>
    /\ UNCHANGED <<state, sendFrom, sel, slot, stock, sold, newSessionKilled, gotCoin, btn,
                   cur, eventVars, phoneVars, coinVars, servoVars>>

\* ---- case ST_IDLE / ST_CASH ----
AcceptLogin ==                          \* coins is dropped: it is a local variable
    /\ GoTo("Loop") /\ Enter("ACCOUNT") /\ coins' = 0
    /\ IF CanAdd(credit) THEN Add(credit) /\ credit' = 0
       ELSE credit' = (IF Fix("result") THEN credit ELSE 0) /\ UNCHANGED bal

SwitchIdleCash ==
    /\ pc = "Switch" /\ state \in {"IDLE", "CASH"}
    /\ loginEv' = FALSE
    /\ IF loginEv /\ (Fix("session") => LoggedIn) THEN AcceptLogin
       ELSE /\ credit' = credit + coins /\ coins' = 0 /\ UNCHANGED bal
            /\ IF state = "CASH" THEN GoTo("Button") /\ UNCHANGED <<state, sel>>
               ELSE /\ GoTo("Loop")
                    /\ IF gotCoin \/ (btn # 0 /\ credit > 0) THEN Enter("CASH")
                       ELSE UNCHANGED <<state, sel>>
    /\ UNCHANGED <<sendFrom, slot, stock, sold, newSessionKilled, gotCoin, btn, cur,
                   logoutEv, buyEv, buyer, phoneVars, coinVars, servoVars>>

\* ---- case ST_ACCOUNT ----
DispensePurchase ==
    /\ GoTo("Loop") /\ sendFrom' = "ACCOUNT" /\ Enter("SEND")
    /\ sold' = sold + Price[buyEv] /\ slot' = buyEv /\ ServoDispense
    /\ coins' = 0
    /\ UNCHANGED <<bal, credit>>

RefundPurchase ==                       \* to whoever is logged in now
    /\ GoTo("AccountRest")
    /\ IF CanAdd(Price[buyEv]) THEN Add(Price[buyEv]) /\ UNCHANGED credit
       ELSE /\ credit' = credit + (IF Fix("result") THEN Price[buyEv] ELSE 0)
            /\ UNCHANGED bal
    /\ UNCHANGED <<state, sendFrom, sel, slot, sold, coins, servoVars>>

SwitchAccount ==                        \* handle_bt_purchase()
    /\ pc = "Switch" /\ state = "ACCOUNT"
    /\ loginEv' = FALSE /\ buyEv' = 0 /\ buyer' = None
    /\ IF buyEv = 0
       THEN /\ GoTo("AccountRest")
            /\ UNCHANGED <<state, sendFrom, sel, slot, sold, coins, servoVars, bal, credit>>
       ELSE IF stock[buyEv] > 0 /\ ServoReady THEN DispensePurchase ELSE RefundPurchase
    /\ UNCHANGED <<stock, newSessionKilled, gotCoin, btn, cur, logoutEv, phoneVars, coinVars>>

SessionOver == IF Fix("session") THEN ~LoggedIn ELSE logoutEv

AccountRest ==
    /\ pc = "AccountRest" /\ logoutEv' = FALSE /\ coins' = 0
    /\ \/ /\ GoTo("Loop") /\ Enter("IDLE") /\ cur' = None       \* logout or 2 min timeout
          /\ newSessionKilled' = (newSessionKilled \/ (SessionOver /\ LoggedIn))
          /\ UNCHANGED bal
       \/ /\ ~SessionOver /\ GoTo("Button")
          /\ IF CanAdd(coins) THEN Add(coins) ELSE UNCHANGED bal
          /\ UNCHANGED <<state, sel, cur, newSessionKilled>>
    /\ UNCHANGED <<sendFrom, credit, slot, stock, sold, gotCoin, btn, loginEv, buyEv, buyer,
                   phoneVars, coinVars, servoVars>>

\* ---- shared by CASH and ACCOUNT ----
TryBuy ==                               \* try_buy()
    IF stock[sel] = 0 \/ Available < Price[sel] \/ ~ServoReady
    THEN sel' = 0 /\ UNCHANGED <<state, sendFrom, credit, slot, sold, bal, servoVars>>
    ELSE /\ IF state = "ACCOUNT" THEN Deduct(Price[sel]) /\ UNCHANGED credit
            ELSE credit' = credit - Price[sel] /\ UNCHANGED bal
         /\ sold' = sold + Price[sel] /\ slot' = sel /\ ServoDispense
         /\ sendFrom' = state /\ Enter("SEND")

HandleButton ==
    /\ pc = "Button" /\ GoTo("Timeouts")
    /\ IF btn = OkButton /\ sel # 0 THEN TryBuy
       ELSE /\ sel' = (IF btn \in Items THEN btn ELSE sel)
            /\ UNCHANGED <<state, sendFrom, credit, slot, sold, bal, servoVars>>
    /\ UNCHANGED <<stock, newSessionKilled, iterVars, cur, eventVars, phoneVars, coinVars>>

Timeouts ==                             \* 10 s selection, 2 min CASH idle
    /\ pc = "Timeouts" /\ GoTo("Loop")
    /\ \/ UNCHANGED <<state, sel>>
       \/ state \in {"CASH", "ACCOUNT"} /\ sel' = 0 /\ UNCHANGED state
       \/ state = "CASH" /\ Enter("IDLE")
    /\ UNCHANGED <<sendFrom, credit, slot, stock, sold, newSessionKilled, iterVars,
                   accountVars, eventVars, phoneVars, coinVars, servoVars>>

MainStep == \/ LoopStart \/ BtTask \/ SendMode \/ ReadInputs \/ CoinsFirst
            \/ SwitchIdleCash \/ SwitchAccount \/ AccountRest \/ HandleButton \/ Timeouts
============================================================================
