----------------------------- MODULE Firmware -----------------------------
(***************************************************************************)
(* Level 3: vending_machine.X = main loop + coin interrupt + phone + servos*)
(* Implements Design, which depends on four things in the C code:          *)
(*   - coins are credited before logins, logouts and purchases are handled *)
(*   - money that account_add() refuses stays in the credit                *)
(*   - the login state comes from account_is_logged_in(), not from events  *)
(*   - bt_task() handles no more input while a BUY is pending              *)
(*                                                                         *)
(* Not modelled: power loss, dropped UART bytes, PWM timing, the LCD, the  *)
(* lengths in the beam pattern that opens the admin menu, reaction times   *)
(* and the record.                                                         *)
(***************************************************************************)
EXTENDS MainLoop

Init ==
    /\ pc = "Loop"
    /\ state = "IDLE" /\ sendFrom = "CASH" /\ credit = 0 /\ sel = 0 /\ slot = 1
    /\ game = FALSE /\ free = FALSE
    /\ stock = [i \in Items |-> InitStock]
    /\ coins = 0 /\ gotCoin = FALSE /\ btn = 0
    /\ bal \in [Accounts -> 0..1] /\ cur = None
    /\ rx = <<>> /\ loginEv = FALSE /\ buyEv = 0
    /\ coinPending = 0 /\ int0 = TRUE /\ started = FALSE /\ servoBusy = FALSE
    /\ coinsIn = 0 /\ cmdsIn = 0
    /\ moneyIn = SumOver(bal, Accounts) /\ sold = 0
    /\ buyer = None

Next == MainStep \/ CoinInterrupt \/ LineArrives \/ ServoStep
Spec == Init /\ [][Next]_vars /\ WF_vars(MainStep) /\ WF_vars(ServoStep)
----------------------------------------------------------------------------
\* Refinement: Firmware implements Design
D == INSTANCE Design WITH
    mode     <- state,
    user     <- cur,
    inbox    <- coinPending + coins,
    order    <- <<buyEv, buyer>>,
    from     <- sendFrom,
    inserted <- moneyIn

ImplementsDesign   == D!Spec
DesignProgress     == D!Progress
DesignDiagram      == D!FollowsDiagram
DesignTypeOK       == D!TypeOK
DesignStock        == D!StockGrowsOnlyInAdmin
DesignPrize        == D!PrizeNeedsGame
DesignGame         == D!GameNeedsPurchase
DesignNeverEmpty   == D!NeverDispenseEmptySlot
----------------------------------------------------------------------------
\* Properties that Design cannot express

MotorOnlyRunsInSend == servoBusy => state = "SEND"

\* Between passes and with no login waiting, the screen mode agrees with the
\* real login state.  Only the pass that finishes dispensing (pc = "Sent") may
\* end in ACCOUNT with nobody logged in: the next pass notices the logout.
SessionMatchesState ==
    (pc \in {"Loop", "Sent"} /\ state # "SEND" /\ ~loginEv)
        => /\ LoggedIn => state = "ACCOUNT"
           /\ state = "ACCOUNT" /\ pc = "Loop" => LoggedIn
============================================================================
