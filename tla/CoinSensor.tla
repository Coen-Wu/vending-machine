---------------------------- MODULE CoinSensor ----------------------------
(* sensor.c: the INT0 interrupt counts a coin and locks itself.  A second  *)
(* coin while locked is not seen at all (documented there), so not modelled.*)
EXTENDS FirmwareVars

CoinInterrupt ==
    /\ coinsIn < MaxCoins /\ int0
    /\ coinPending' = coinPending + 1 /\ int0' = FALSE
    /\ coinsIn' = coinsIn + 1 /\ moneyIn' = moneyIn + 1
    /\ UNCHANGED <<pc, mainVars, iterVars, accountVars, eventVars, phoneVars, servoVars>>

TakeCoins ==                            \* sensor_coin_take()
    /\ coins' = coinPending /\ gotCoin' = (coinPending > 0)
    /\ coinPending' = 0 /\ int0' = TRUE
    /\ UNCHANGED <<coinsIn, moneyIn>>
============================================================================
