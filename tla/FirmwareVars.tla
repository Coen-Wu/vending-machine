--------------------------- MODULE FirmwareVars ---------------------------
(* Level 3: the variables of vending_machine.X, grouped by C file.         *)
EXTENDS VendingDefs

CONSTANTS MaxCoins, MaxCmds, MaxQueue,
          Fixes       \* proposed corrections, see Firmware.tla; {} = as written

VARIABLES
    pc,                                 \* position in the main loop
    state, sendFrom, credit, sel, slot, stock,          \* machine.c
    coins, gotCoin, btn,                                \* machine.c, per iteration
    bal, cur,                                           \* account.c
    rx, loginEv, logoutEv, buyEv,                       \* bt.c
    coinPending, int0,                                  \* sensor.c
    started, servoBusy,                                 \* servo.c
    coinsIn, cmdsIn,                                    \* bounds on the environment
    moneyIn, sold, buyer, newSessionKilled              \* history, for properties

mainVars    == <<state, sendFrom, credit, sel, slot, stock, sold, newSessionKilled>>
iterVars    == <<coins, gotCoin, btn>>
accountVars == <<bal, cur>>
eventVars   == <<loginEv, logoutEv, buyEv, buyer>>
phoneVars   == <<rx, cmdsIn>>
coinVars    == <<coinPending, int0, coinsIn, moneyIn>>
servoVars   == <<started, servoBusy>>
vars == <<pc, mainVars, iterVars, accountVars, eventVars, phoneVars, coinVars, servoVars>>

Fix(f) == f \in Fixes
============================================================================
