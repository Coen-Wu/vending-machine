# Proposal

## Why

The machine can take a customer's money and give nothing back when coins, phone logins and purchases overlap. The TLA+ model in `tla/` found five such cases, and all five also happen when the C code is run on a computer:

| Situation | What happens now |
|---|---|
| A coin and a login both arrive during a cash dispense | The coin is lost |
| The phone logs in, then disconnects, during a cash dispense | The leftover credit is lost. The screen shows an account with nobody logged in, and further coins are lost too |
| The phone disconnects and logs in again during an account dispense | The new login is answered `OK`, then logged out |
| Two `BUY` commands are handled in the same pass of the main loop | Both are charged, one item is dispensed |
| `BUY` for a sold-out item, then a logout or another login in the same pass | The refund is lost, or goes to the other account |

The first three can happen at any time during the 3 seconds of dispensing. The last two need the commands to arrive within a few milliseconds of each other.

## What Changes

- Every detected coin is credited before anything else is handled: to the account in account mode, otherwise to the cash credit.
- Credit, coins and refunds that do not fit into an account stay on the machine as cash credit instead of disappearing.
- The machine goes by whether somebody is logged in now, not by past login and logout notifications.
- After a `BUY` has been charged, no further phone command is handled until that purchase is dispensed or refunded. A second `BUY` sent right behind it is answered `BUSY` and not charged.
- A login that replaces another one in account mode clears the selected item, so a new customer cannot pay for the previous one's choice.
- Screen text: logging in from the idle screen with leftover credit now shows `Saved $10`, as it already does from cash mode. `Account full` is new.
- The TLA+ model describes the corrected firmware, and its cases for the old behaviour are removed.

Out of scope: a second coin inserted while dispensing, which the sensor does not see; losing power between charging and dispensing, or while a balance is being written; returning coins.

## Capabilities

### New Capabilities

- `payment`: what happens to inserted coins, cash credit, account balances and refunds.
- `account-session`: when an account counts as logged in, and how logins and logouts change what the machine shows.

### Modified Capabilities

None.

## Impact

- **Firmware:** `machine.c`, and `bt.c` and `bt.h`. The Bluetooth module is owned by 林勁博, who should agree to its part before it is changed. `bt_logout_event()` is removed. Phone commands and replies keep their format.
- **Tests:** `test/test_machine.c` gains tests, and one existing expectation changes (`Saved $10`). `test/test_bt.c` is new, with more registers in `test/fake/`.
- **Model:** `tla/`.
- **Docs:** `README.md` (known problems, progress) and `AGENTS.md` (formal model, test coverage, architecture).
- **MPLAB X project:** no new files.
