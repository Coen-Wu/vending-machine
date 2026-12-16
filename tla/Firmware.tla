----------------------------- MODULE Firmware -----------------------------
(***************************************************************************)
(* Level 3: vending_machine.X = main loop + coin interrupt + phone + servos*)
(* Implements Design when all Fixes are applied, but not as written.       *)
(*                                                                         *)
(* Fixes: {} is the firmware as written; the proposed corrections are      *)
(*   "coins"   credit coins before handling login/logout/BUY               *)
(*   "result"  act on account_add() failing instead of dropping the money  *)
(*   "session" decide login state from account_is_logged_in(), not events  *)
(*   "buy"     bt_task() handles no more input while a BUY is pending      *)
(*                                                                         *)
(* Not modelled: power loss, dropped UART bytes, PWM timing, the LCD.      *)
(***************************************************************************)
EXTENDS MainLoop

Init ==
    /\ pc = "Loop"
    /\ state = "IDLE" /\ sendFrom = "CASH" /\ credit = 0 /\ sel = 0 /\ slot = 1
    /\ stock = [i \in Items |-> InitStock]
    /\ coins = 0 /\ gotCoin = FALSE /\ btn = 0
    /\ bal \in [Accounts -> 0..1] /\ cur = None
    /\ rx = <<>> /\ loginEv = FALSE /\ logoutEv = FALSE /\ buyEv = 0
    /\ coinPending = 0 /\ int0 = TRUE /\ started = FALSE /\ servoBusy = FALSE
    /\ coinsIn = 0 /\ cmdsIn = 0
    /\ moneyIn = SumOver(bal, Accounts) /\ sold = 0
    /\ buyer = None /\ newSessionKilled = FALSE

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
DesignNeverEmpty   == D!NeverDispenseEmptySlot
----------------------------------------------------------------------------
\* Properties that Design cannot express

MotorOnlyRunsInSend == servoBusy => state = "SEND"

\* A login answered OK is not cancelled by an earlier logout.  (To Design this
\* looks like a timeout, which may happen at any moment.)
NewLoginSurvives == ~newSessionKilled

\* With no event waiting, the screen mode agrees with the real login state.
SessionMatchesState ==
    (pc = "Loop" /\ state # "SEND" /\ ~loginEv /\ ~logoutEv)
        => (state = "ACCOUNT" <=> LoggedIn)
============================================================================
