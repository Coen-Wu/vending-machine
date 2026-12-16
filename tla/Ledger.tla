------------------------------ MODULE Ledger ------------------------------
(***************************************************************************)
(* Level 1: where the money is.  Money only ever moves; it never vanishes  *)
(* or appears, except that a customer can insert a coin.                   *)
(***************************************************************************)
EXTENDS VendingDefs

VARIABLES inserted,   \* everything ever put in (including opening balances)
          held,       \* in the machine, not (yet) in an account
          bal,        \* account balances
          sold        \* exchanged for products
vars == <<inserted, held, bal, sold>>

Init == /\ bal \in [Accounts -> 0..1]
        /\ inserted = SumOver(bal, Accounts)
        /\ held = 0 /\ sold = 0

Insert == inserted' = inserted + 1 /\ held' = held + 1 /\ UNCHANGED <<bal, sold>>

Deposit(a, n) ==
    /\ n <= held /\ bal[a] + n <= BalMax
    /\ held' = held - n /\ bal' = [bal EXCEPT ![a] = @ + n]
    /\ UNCHANGED <<inserted, sold>>

Withdraw(a, n) ==                       \* paid for, not dispensed yet
    /\ n <= bal[a]
    /\ held' = held + n /\ bal' = [bal EXCEPT ![a] = @ - n]
    /\ UNCHANGED <<inserted, sold>>

SellFromHeld(n) ==
    n <= held /\ held' = held - n /\ sold' = sold + n /\ UNCHANGED <<inserted, bal>>

SellFromAccount(a, n) ==
    /\ n <= bal[a]
    /\ bal' = [bal EXCEPT ![a] = @ - n] /\ sold' = sold + n
    /\ UNCHANGED <<inserted, held>>

Next == \/ Insert
        \/ \E a \in Accounts, n \in 1..BalMax : Deposit(a, n)
        \/ \E a \in Accounts, i \in Items : Withdraw(a, Price[i])
        \/ \E i \in Items : SellFromHeld(Price[i])
        \/ \E a \in Accounts, i \in Items : SellFromAccount(a, Price[i])

Spec == Init /\ [][Next]_vars
----------------------------------------------------------------------------
TypeOK    == held \in Nat /\ sold \in Nat /\ bal \in [Accounts -> 0..BalMax]
Conserved == inserted = held + SumOver(bal, Accounts) + sold
Bounded   == inserted <= 4              \* TLC state constraint
============================================================================
