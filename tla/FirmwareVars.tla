--------------------------- MODULE FirmwareVars ---------------------------
(* Level 3: the variables of vending_machine.X, grouped by C file.         *)
EXTENDS VendingDefs

CONSTANTS MaxCoins, MaxCmds, MaxQueue

VARIABLES
    pc,                                 \* position in the main loop
    state, sendFrom, credit, sel, slot, stock,          \* machine.c
    game, free,                                         \* machine.c, reaction game
    coins, gotCoin, btn,                                \* machine.c, per iteration
    bal, cur,                                           \* account.c
    rx, loginEv, buyEv,                                 \* bt.c
    coinPending, int0,                                  \* sensor.c
    started, servoBusy,                                 \* servo.c
    coinsIn, cmdsIn,                                    \* bounds on the environment
    moneyIn, sold, buyer                                \* history, for properties

mainVars    == <<state, sendFrom, credit, sel, slot, stock, sold, game, free>>
iterVars    == <<coins, gotCoin, btn>>
accountVars == <<bal, cur>>
eventVars   == <<loginEv, buyEv, buyer>>
phoneVars   == <<rx, cmdsIn>>
coinVars    == <<coinPending, int0, coinsIn, moneyIn>>
servoVars   == <<started, servoBusy>>
vars == <<pc, mainVars, iterVars, accountVars, eventVars, phoneVars, coinVars, servoVars>>
============================================================================
