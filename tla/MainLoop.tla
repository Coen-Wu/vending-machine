----------------------------- MODULE MainLoop -----------------------------
(***************************************************************************)
(* machine.c: one action per piece of machine_step().  Timeouts may fire   *)
(* at any moment and any button may be pressed in any iteration.           *)
(***************************************************************************)
EXTENDS Bluetooth, CoinSensor, Servo

OkButton  == 9
Available == IF state = "ACCOUNT" THEN Balance ELSE credit

GoTo(label) == pc' = label
Enter(s)    == state' = s /\ sel' = 0 /\ game' = FALSE        \* drawing a screen ends the game
EndOfPass   == GoTo(IF game' THEN "Game" ELSE "Loop")

LoopStart ==
    /\ pc \in {"Loop", "Sent"} /\ GoTo("BtTask")
    /\ btn' = 0 /\ gotCoin' = FALSE     \* dead here; keeps the state space small
    /\ UNCHANGED <<mainVars, coins, accountVars, eventVars, phoneVars, coinVars, servoVars>>

SendMode ==                             \* if (state == ST_SEND) ... continue;
    /\ pc = "Send"
    /\ IF state # "SEND" THEN GoTo("Take") /\ UNCHANGED <<state, sel, stock, game, free>>
       ELSE /\ GoTo(IF servoBusy THEN "Loop" ELSE "Sent")
            /\ IF servoBusy THEN UNCHANGED <<state, sel, stock, game, free>>
               ELSE /\ stock' = [stock EXCEPT ![slot] = IF @ > 0 THEN @ - 1 ELSE 0]
                    /\ state' = IF sendFrom = "ACCOUNT" THEN "ACCOUNT"
                                ELSE IF credit > 0 THEN "CASH" ELSE "IDLE"
                    /\ sel' = 0
                    /\ game' = ~free /\ free' = FALSE     \* starts after "Thank you!"
    /\ UNCHANGED <<sendFrom, credit, slot, sold, iterVars, accountVars,
                   eventVars, phoneVars, coinVars, servoVars>>

ReadInputs ==                           \* sensor_coin_take(), read_button()
    /\ pc = "Take" /\ GoTo("CoinsFirst")
    /\ TakeCoins
    /\ btn' \in {0, OkButton} \cup Items
    /\ UNCHANGED <<mainVars, accountVars, eventVars, phoneVars, servoVars>>

CoinsFirst ==                           \* coins go to the account only in ACCOUNT
    /\ pc = "CoinsFirst" /\ GoTo("Switch")
    /\ coins' = 0
    /\ IF coins = 0 THEN UNCHANGED <<bal, credit>>
       ELSE IF state = "ACCOUNT" /\ CanAdd(coins) THEN Add(coins) /\ UNCHANGED credit
       ELSE credit' = credit + coins /\ UNCHANGED bal
    /\ game' \in IF coins = 0 THEN {game} ELSE {game, FALSE}     \* redraws unless a message shows
    /\ UNCHANGED <<state, sendFrom, sel, slot, stock, sold, free, gotCoin, btn,
                   cur, eventVars, phoneVars, coinVars, servoVars>>

\* ---- case ST_IDLE / ST_CASH ----
AcceptLogin ==                          \* login_with_credit()
    /\ GoTo("Loop") /\ Enter("ACCOUNT")
    /\ IF CanAdd(credit) THEN Add(credit) /\ credit' = 0 ELSE UNCHANGED <<bal, credit>>

SwitchIdleCash ==
    /\ pc = "Switch" /\ state \in {"IDLE", "CASH"}
    /\ loginEv' = FALSE
    /\ IF loginEv /\ LoggedIn THEN AcceptLogin
       ELSE /\ UNCHANGED <<bal, credit>>
            /\ IF state = "CASH" THEN GoTo("Button") /\ UNCHANGED <<state, sel, game>>
               ELSE /\ IF gotCoin \/ (btn # 0 /\ credit > 0) THEN Enter("CASH")
                       ELSE \/ UNCHANGED <<state, sel, game>>
                            \/ btn = 0 /\ ~game /\ Enter("ADMIN")   \* beam pattern complete
                    /\ EndOfPass
    /\ UNCHANGED <<sendFrom, slot, stock, sold, free, coins, gotCoin, btn, cur,
                   buyEv, buyer, phoneVars, coinVars, servoVars>>

\* ---- case ST_ADMIN ----
SwitchAdmin ==                          \* sales and account count change nothing here
    /\ pc = "Switch" /\ state = "ADMIN"
    /\ loginEv' = FALSE
    /\ IF loginEv /\ LoggedIn THEN AcceptLogin /\ UNCHANGED stock
       ELSE /\ GoTo("Loop") /\ UNCHANGED <<bal, credit>>
            /\ \/ UNCHANGED <<state, sel, stock, game>>
               \/ /\ btn # 0 /\ stock' = [i \in Items |-> InitStock]     \* button 2
                  /\ UNCHANGED <<state, sel, game>>
               \/ Enter("IDLE") /\ UNCHANGED stock      \* button 4, or 60 s timeout
    /\ UNCHANGED <<sendFrom, slot, sold, free, coins, gotCoin, btn, cur,
                   buyEv, buyer, phoneVars, coinVars, servoVars>>

\* ---- case ST_ACCOUNT ----
DispensePurchase ==
    /\ GoTo("Loop") /\ sendFrom' = "ACCOUNT" /\ Enter("SEND")
    /\ sold' = sold + Price[buyEv] /\ slot' = buyEv /\ ServoDispense
    /\ UNCHANGED <<bal, credit>>

\* A login in account mode clears the selection and ends the game.
NewSelection == IF loginEv THEN 0 ELSE sel

RefundPurchase ==                       \* to the buyer: bt_task() has handled nothing since
    /\ GoTo("AccountRest")
    /\ IF CanAdd(Price[buyEv]) THEN Add(Price[buyEv]) /\ UNCHANGED credit
       ELSE credit' = credit + Price[buyEv] /\ UNCHANGED bal
    /\ sel' = NewSelection /\ game' = FALSE
    /\ UNCHANGED <<state, sendFrom, slot, sold, servoVars>>

SwitchAccount ==                        \* handle_bt_purchase()
    /\ pc = "Switch" /\ state = "ACCOUNT"
    /\ loginEv' = FALSE /\ buyEv' = 0 /\ buyer' = None
    /\ IF buyEv = 0
       THEN /\ GoTo("AccountRest") /\ sel' = NewSelection
            /\ game' = (game /\ ~loginEv)
            /\ UNCHANGED <<state, sendFrom, slot, sold, servoVars, bal, credit>>
       ELSE IF stock[buyEv] > 0 /\ ServoReady THEN DispensePurchase ELSE RefundPurchase
    /\ UNCHANGED <<stock, free, iterVars, cur, phoneVars, coinVars>>

AccountRest ==
    /\ pc = "AccountRest"
    /\ \/ /\ GoTo("Loop") /\ Enter("IDLE") /\ cur' = None       \* logout or 2 min timeout
       \/ /\ LoggedIn /\ GoTo("Button")
          /\ UNCHANGED <<state, sel, cur, game>>
    /\ UNCHANGED <<sendFrom, credit, slot, stock, sold, free, iterVars, bal, eventVars,
                   phoneVars, coinVars, servoVars>>

\* ---- shared by CASH and ACCOUNT ----
TryBuy ==                               \* try_buy()
    IF stock[sel] = 0 \/ Available < Price[sel] \/ ~ServoReady
    THEN sel' = 0 /\ game' = FALSE /\ UNCHANGED <<state, sendFrom, credit, slot, sold, bal, servoVars>>
    ELSE /\ IF state = "ACCOUNT" THEN Deduct(Price[sel]) /\ UNCHANGED credit
            ELSE credit' = credit - Price[sel] /\ UNCHANGED bal
         /\ sold' = sold + Price[sel] /\ slot' = sel /\ ServoDispense
         /\ sendFrom' = state /\ Enter("SEND")

HandleButton ==
    /\ pc = "Button" /\ GoTo("Timeouts")
    /\ IF btn = OkButton /\ sel # 0 THEN TryBuy
       ELSE /\ sel' = (IF btn \in Items THEN btn ELSE sel)
            /\ game' = (game /\ btn \notin Items)
            /\ UNCHANGED <<state, sendFrom, credit, slot, sold, bal, servoVars>>
    /\ UNCHANGED <<stock, free, iterVars, cur, eventVars, phoneVars, coinVars>>

Timeouts ==                             \* 10 s selection, 2 min CASH idle
    /\ pc = "Timeouts"
    /\ \/ UNCHANGED <<state, sel, game>>
       \/ state \in {"CASH", "ACCOUNT"} /\ sel' = 0 /\ UNCHANGED state
          /\ game' = (game /\ sel = 0)
       \/ state = "CASH" /\ Enter("IDLE")
    /\ EndOfPass
    /\ UNCHANGED <<sendFrom, credit, slot, stock, sold, free, iterVars,
                   accountVars, eventVars, phoneVars, coinVars, servoVars>>

\* ---- after the switch, only if nothing in this pass ended the game ----
GameStep ==                             \* goes on, ends without a prize, or a record
    /\ pc = "Game" /\ GoTo("Loop")
    /\ \/ game' \in {game, FALSE}
          /\ UNCHANGED <<state, sel, sendFrom, slot, free, servoVars>>
       \/ /\ stock[Prize] > 0 /\ ServoReady
          /\ Enter("SEND") /\ sendFrom' = state /\ slot' = Prize /\ free' = TRUE
          /\ ServoDispense
    /\ UNCHANGED <<credit, stock, sold, iterVars, accountVars, eventVars, phoneVars, coinVars>>

MainStep == \/ LoopStart \/ BtTask \/ SendMode \/ ReadInputs \/ CoinsFirst
            \/ SwitchIdleCash \/ SwitchAdmin \/ SwitchAccount \/ AccountRest \/ HandleButton \/ Timeouts
            \/ GameStep
============================================================================
