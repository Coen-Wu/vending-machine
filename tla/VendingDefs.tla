---------------------------- MODULE VendingDefs ----------------------------
(* Constants and helpers shared by all levels.  Money is in units of $10. *)
EXTENDS Integers, Sequences, FiniteSets, TLC

CONSTANTS Accounts, None, BalMax, InitStock

Items    == 1..2
Price    == <<1, 2>>
Prize    == 2               \* the item given away for a record
Symmetry == Permutations(Accounts)

RECURSIVE SumOver(_, _)
SumOver(f, S) == IF S = {} THEN 0
                 ELSE LET x == CHOOSE y \in S : TRUE IN f[x] + SumOver(f, S \ {x})
============================================================================
