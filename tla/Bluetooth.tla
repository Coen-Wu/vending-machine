----------------------------- MODULE Bluetooth -----------------------------
(* bt.c: lines arrive at any time; bt_task() runs the complete lines, but  *)
(* none while a BUY waits for machine.c.                                   *)
(* REG behaves like LOGIN and "OK+LOST" like LOGOUT.                       *)
EXTENDS Account

Commands == [op : {"LOGIN"}, acc : Accounts] \cup [op : {"LOGOUT"}]
            \cup [op : {"BUY"}, item : Items]

LineArrives ==
    /\ cmdsIn < MaxCmds /\ Len(rx) < MaxQueue
    /\ \E c \in Commands : rx' = Append(rx, c)
    /\ cmdsIn' = cmdsIn + 1
    /\ UNCHANGED <<pc, mainVars, iterVars, accountVars, eventVars, coinVars, servoVars>>

CmdLogin(a) == cur' = a /\ loginEv' = TRUE /\ UNCHANGED <<bal, buyEv, buyer>>

CmdLogout ==
    cur' = None /\ UNCHANGED <<bal, eventVars>>

CmdBuy(i) ==
    IF LoggedIn /\ state # "SEND" /\ Balance >= Price[i]
    THEN Deduct(Price[i]) /\ buyEv' = i /\ buyer' = cur /\ UNCHANGED <<cur, loginEv>>
    ELSE UNCHANGED <<accountVars, eventVars>>

MoreInput == rx # <<>> /\ buyEv = 0

BtTask ==
    /\ pc = "BtTask"
    /\ IF MoreInput
       THEN /\ LET c == Head(rx) IN
                 CASE c.op = "LOGIN"  -> CmdLogin(c.acc)
                   [] c.op = "LOGOUT" -> CmdLogout
                   [] c.op = "BUY"    -> CmdBuy(c.item)
            /\ rx' = Tail(rx) /\ UNCHANGED pc
       ELSE pc' = "Send" /\ UNCHANGED <<accountVars, eventVars, rx>>
    /\ UNCHANGED <<cmdsIn, mainVars, iterVars, coinVars, servoVars>>
============================================================================
