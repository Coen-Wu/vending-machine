------------------------------ MODULE Account ------------------------------
(* account.c: balances in EEPROM and the current login. *)
EXTENDS FirmwareVars

LoggedIn  == cur # None
Balance   == IF LoggedIn THEN bal[cur] ELSE 0
CanAdd(n) == LoggedIn /\ n > 0 /\ bal[cur] + n <= BalMax    \* account_add() returns 1
Add(n)    == bal' = [bal EXCEPT ![cur] = @ + n]
Deduct(n) == bal' = [bal EXCEPT ![cur] = @ - n]
============================================================================
