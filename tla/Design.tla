------------------------------ MODULE Design ------------------------------
(***************************************************************************)
(* Level 2: what the machine should do (state diagram in ../README.md),    *)
(* with no interrupts, main loop or event flags.  Implements Ledger.       *)
(***************************************************************************)
EXTENDS VendingDefs

VARIABLES mode,       \* IDLE, CASH, ACCOUNT, SEND or ADMIN
          user,       \* who is logged in, or None
          inbox,      \* coins detected but not credited yet
          credit,     \* cash credit on the machine
          bal,        \* account balances
          order,      \* BLE purchase paid for but not dispensed: <<item, buyer>>
          slot, from, \* SEND only: product, and the mode that paid for it
          game,       \* the reaction game is on (or about to start): a prize can be won
          free,       \* SEND only: the product is a prize
          stock, sold, inserted
vars == <<mode, user, inbox, credit, bal, order, slot, from, game, free, stock, sold, inserted>>

NoOrder == <<0, None>>

Init == /\ mode = "IDLE" /\ user = None /\ order = NoOrder
        /\ inbox = 0 /\ credit = 0 /\ sold = 0
        /\ bal \in [Accounts -> 0..1] /\ inserted = SumOver(bal, Accounts)
        /\ stock = [i \in Items |-> InitStock]
        /\ slot = 1 /\ from = "CASH" /\ game = FALSE /\ free = FALSE

\* Money n goes to account a, or to the credit only if the account is missing or full
Store(a, n) ==
    IF a # None /\ bal[a] + n <= BalMax
    THEN bal' = [bal EXCEPT ![a] = @ + n] /\ UNCHANGED credit
    ELSE credit' = credit + n /\ UNCHANGED bal

\* ---- Coins ----
InsertCoin == /\ inbox' = inbox + 1 /\ inserted' = inserted + 1
              /\ UNCHANGED <<mode, user, credit, bal, order, slot, from, stock, sold>>

CreditCoins == \E n \in 1..inbox :      \* to the account only in account mode
    /\ inbox' = inbox - n /\ Store(IF mode = "ACCOUNT" THEN user ELSE None, n)
    /\ UNCHANGED <<mode, user, order, slot, from, stock, sold, inserted>>

\* ---- Login and logout: may happen in any mode, the mode follows later ----
Login(a) == /\ user' = a
            /\ UNCHANGED <<mode, inbox, credit, bal, order, slot, from, stock, sold, inserted>>
Logout   == /\ user' = None
            /\ UNCHANGED <<mode, inbox, credit, bal, order, slot, from, stock, sold, inserted>>

\* ---- The arrows of the diagram ----
OpenCash ==                             \* IDLE -> CASH, possibly crediting coins too
    /\ mode = "IDLE" /\ mode' = "CASH"
    /\ \E n \in 0..inbox : inbox' = inbox - n /\ credit' = credit + n
    /\ credit' > 0
    /\ UNCHANGED <<user, bal, order, slot, from, stock, sold, inserted>>

CloseCash ==                            \* CASH -> IDLE, the credit stays
    /\ mode = "CASH" /\ mode' = "IDLE"
    /\ UNCHANGED <<user, inbox, credit, bal, order, slot, from, stock, sold, inserted>>

OpenAccount ==                          \* IDLE/CASH/ADMIN -> ACCOUNT, the credit moves along
    /\ mode \in {"IDLE", "CASH", "ADMIN"} /\ user # None /\ mode' = "ACCOUNT"
    /\ IF bal[user] + credit <= BalMax
       THEN bal' = [bal EXCEPT ![user] = @ + credit] /\ credit' = 0
       ELSE UNCHANGED <<bal, credit>>
    /\ UNCHANGED <<user, inbox, order, slot, from, stock, sold, inserted>>

CloseAccount ==                         \* ACCOUNT -> IDLE: logged out, or timeout
    /\ mode = "ACCOUNT" /\ order = NoOrder /\ mode' = "IDLE" /\ user' = None
    /\ UNCHANGED <<inbox, credit, bal, order, slot, from, stock, sold, inserted>>

OpenAdmin ==                            \* IDLE -> ADMIN, by the beam pattern
    /\ mode = "IDLE" /\ ~game /\ mode' = "ADMIN"
    /\ UNCHANGED <<user, inbox, credit, bal, order, slot, from, stock, sold, inserted>>

CloseAdmin ==                           \* ADMIN -> IDLE: button 4, or timeout
    /\ mode = "ADMIN" /\ mode' = "IDLE"
    /\ UNCHANGED <<user, inbox, credit, bal, order, slot, from, stock, sold, inserted>>

Restock ==                              \* the operator has filled every slot
    /\ mode = "ADMIN" /\ stock' = [i \in Items |-> InitStock]
    /\ UNCHANGED <<mode, user, inbox, credit, bal, order, slot, from, sold, inserted>>

StartDispensing(i) ==
    /\ stock[i] > 0 /\ mode' = "SEND" /\ slot' = i /\ from' = mode
    /\ sold' = sold + Price[i] /\ game' = FALSE /\ free' = FALSE

BuyWithCredit(i) ==                     \* CASH -> SEND
    /\ mode = "CASH" /\ credit >= Price[i] /\ credit' = credit - Price[i]
    /\ StartDispensing(i)
    /\ UNCHANGED <<user, inbox, bal, order, stock, inserted>>

BuyWithAccount(i) ==                    \* ACCOUNT -> SEND, product buttons
    /\ mode = "ACCOUNT" /\ user # None /\ bal[user] >= Price[i]
    /\ bal' = [bal EXCEPT ![user] = @ - Price[i]]
    /\ StartDispensing(i)
    /\ UNCHANGED <<user, inbox, credit, order, stock, inserted>>

FinishDispensing ==                     \* SEND -> ACCOUNT / CASH / IDLE
    /\ mode = "SEND" /\ stock' = [stock EXCEPT ![slot] = @ - 1]
    /\ mode' = IF from = "ACCOUNT" THEN "ACCOUNT" ELSE IF credit > 0 THEN "CASH" ELSE "IDLE"
    /\ game' = ~free /\ free' = FALSE         \* a game after a purchase, not after a prize
    /\ UNCHANGED <<user, inbox, credit, bal, order, slot, from, sold, inserted>>

\* ---- BLE purchase: pay first, then dispense or refund the buyer ----
PlaceOrder(i) ==
    /\ mode # "SEND" /\ order = NoOrder /\ user # None /\ bal[user] >= Price[i]
    /\ bal' = [bal EXCEPT ![user] = @ - Price[i]] /\ order' = <<i, user>>
    /\ UNCHANGED <<mode, user, inbox, credit, slot, from, stock, sold, inserted>>

DispenseOrder ==                        \* ACCOUNT -> SEND
    /\ mode = "ACCOUNT" /\ order # NoOrder /\ StartDispensing(order[1])
    /\ order' = NoOrder
    /\ UNCHANGED <<user, inbox, credit, bal, stock, inserted>>

RefundOrder ==                          \* sold out, or the motors are not ready
    /\ order # NoOrder /\ Store(order[2], Price[order[1]]) /\ order' = NoOrder
    /\ UNCHANGED <<mode, user, inbox, slot, from, stock, sold, inserted>>

\* ---- Reaction game: anything else that happens may end it ----
WinPrize ==                             \* IDLE/CASH/ACCOUNT -> SEND, nobody pays
    /\ game /\ order = NoOrder /\ mode \in {"IDLE", "CASH", "ACCOUNT"} /\ stock[Prize] > 0
    /\ mode' = "SEND" /\ slot' = Prize /\ from' = mode /\ game' = FALSE /\ free' = TRUE
    /\ UNCHANGED <<user, inbox, credit, bal, order, stock, sold, inserted>>

EndGame == /\ game /\ game' = FALSE
           /\ UNCHANGED <<mode, user, inbox, credit, bal, order, slot, from, free,
                          stock, sold, inserted>>

MayEndGame == game' \in {game, FALSE} /\ UNCHANGED free

Next == \/ /\ \/ InsertCoin \/ CreditCoins \/ Logout \/ \E a \in Accounts : Login(a)
              \/ OpenCash \/ CloseCash \/ OpenAccount \/ CloseAccount
              \/ \E i \in Items : PlaceOrder(i)
              \/ RefundOrder \/ OpenAdmin \/ CloseAdmin \/ Restock
           /\ MayEndGame
        \/ \E i \in Items : BuyWithCredit(i) \/ BuyWithAccount(i)
        \/ DispenseOrder \/ FinishDispensing \/ WinPrize \/ EndGame

Spec == Init /\ [][Next]_vars
----------------------------------------------------------------------------
TypeOK ==
    /\ mode \in {"IDLE", "CASH", "ACCOUNT", "SEND", "ADMIN"} /\ user \in Accounts \cup {None}
    /\ inbox \in Nat /\ credit \in Nat /\ sold \in Nat
    /\ bal \in [Accounts -> 0..BalMax] /\ stock \in [Items -> 0..InitStock]
    /\ game \in BOOLEAN /\ free \in BOOLEAN
    /\ order \in {NoOrder} \cup (Items \X Accounts)

NeverDispenseEmptySlot == mode = "SEND" => stock[slot] > 0

Diagram == { <<"IDLE","CASH">>, <<"IDLE","ACCOUNT">>, <<"CASH","IDLE">>,
             <<"CASH","ACCOUNT">>, <<"CASH","SEND">>, <<"ACCOUNT","IDLE">>,
             <<"ACCOUNT","SEND">>, <<"SEND","IDLE">>, <<"SEND","CASH">>,
             <<"SEND","ACCOUNT">>, <<"IDLE","ADMIN">>, <<"ADMIN","IDLE">>,
             <<"ADMIN","ACCOUNT">>, <<"IDLE","SEND">> }
FollowsDiagram == [][mode' # mode => <<mode, mode'>> \in Diagram]_vars

StockGrowsOnlyInAdmin ==
    [][(\E i \in Items : stock'[i] > stock[i]) => mode = "ADMIN"]_vars

\* A dispense that nobody paid for needs a game, and a game needs a paid dispense
PrizeNeedsGame ==
    [][(mode # "SEND" /\ mode' = "SEND" /\ sold' = sold) => game /\ mode # "ADMIN"]_vars
GameNeedsPurchase ==
    [][(~game /\ game') => mode = "SEND" /\ ~free]_vars

\* Progress the implementation must provide; Spec itself only says what is allowed.
Progress == /\ (mode = "SEND") ~> (mode # "SEND")
            /\ (order # NoOrder) ~> (order = NoOrder)
            /\ (inbox > 0) ~> (inbox = 0)

Bounded == inserted <= 4                \* TLC state constraint
----------------------------------------------------------------------------
\* Refinement: Design implements Ledger
Money == INSTANCE Ledger WITH
    held <- inbox + credit + (IF order = NoOrder THEN 0 ELSE Price[order[1]])
ImplementsLedger == Money!Spec
MoneyConserved   == Money!Conserved
============================================================================
