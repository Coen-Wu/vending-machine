# Tasks

## 1. Update the TLA+ model

One commit. From here until group 4 the model describes the firmware this change is heading for.

- [x] 1.1 Change `tla/` as listed in `design.md`: coins by mode in `Design.tla`, the four corrections made unconditional in the firmware modules, and `Fixes`, `logoutEv`, `newSessionKilled` and `NewLoginSurvives` removed. Update `Firmware.cfg`, the cases in `run.sh` and `tla/README.md`. Verify that `tla/run.sh` passes and that no removed name is left in `tla/`.
- [x] 1.2 Check that the model can still fail: undo each of the four corrections in turn in a scratch copy and verify that `ImplementsDesign` or `SessionMatchesState` is violated each time.

## 2. Phone input waits for a purchase

Agree on the `bt.c` part of `design.md` with 林勁博 before starting. Two commits: one for 2.1, one for 2.2 and 2.3.

- [x] 2.1 Add `test/test_bt.c` with the real `account.c`, the missing registers in `test/fake/`, and an entry in `test/Makefile`. Cover what works today: register, login, `BUY`, `BAL`, `LOGOUT`, `OK+LOST` and `BUSY`. Verify that `make -C test test_bt` and `make -C test sanitize` pass. Update the list of untested files in `AGENTS.md`.
- [ ] 2.2 Add tests for `BUY,1` followed at once by `BUY,1`, by `LOGOUT`, and by a login to another account. After one `bt_task()` only the first command must have taken effect. After the event is taken, the next call must handle the rest, with `BUSY` for the second purchase while dispensing. Verify that they fail because all commands are handled in one call.
- [ ] 2.3 Make `bt_task()` stop reading input while a purchase is waiting, and say so in `bt.h`. Verify that `make -C test` passes.

## 3. No money is dropped

Two commits: one for 3.1 and 3.2, one for 3.3 and 3.4.

- [ ] 3.1 Give the fake account in `test/test_machine.c` a login state that the `login()` and `logout()` helpers change, so that its `account_add()` refuses money while logged out like the real one. Verify that the existing tests still pass, then add tests for the three coin scenarios in `specs/payment/spec.md`: a coin together with a login, a logout and a phone purchase. Verify that each fails because $10 is missing.
- [ ] 3.2 Credit coins in one place in `machine_step()`. Verify that `make -C test` passes without changing existing tests.
- [ ] 3.3 Give the fake `account_add()` the $9999 limit and add tests for credit, a coin and a refund that do not fit, each still shown as credit after logout, with the `Account full` texts from the spec. Change `login_from_idle_moves_kept_credit_into_account` to expect `Saved $10`. Verify that they fail because the money is gone or the text differs.
- [ ] 3.4 Act on the result of `account_add()` for logins, coins and refunds, with one helper for both login branches. Verify that `make -C test` passes.

## 4. The machine follows the real login state

Two commits: one for 4.1 and 4.2, one for 4.3 and 4.4.

- [ ] 4.1 In `test/test_machine.c`, add a fake `account_is_logged_in()` and move the mid-pass clock tick as described in `design.md`. Add tests for login then disconnect during a cash dispense (credit kept, cash mode), and for disconnect then login during an account dispense (still logged in). Verify that only the new tests fail, for those reasons.
- [ ] 4.2 Use `account_is_logged_in()` in `machine.c` as described in `design.md`, and remove `bt_logout_event()` and its flag from `bt.c`, `bt.h` and the fake. Verify that `make -C test` passes.
- [ ] 4.3 Add a test that a login in account mode clears the selection, and that OK then buys nothing. Verify that it fails because the item is bought.
- [ ] 4.4 Clear the selection on a login event in account mode. Verify that `make -C test` passes.

## 5. Documentation

One commit.

- [ ] 5.1 In `README.md`, remove the known problem and the `asis-refine` example, tick the progress item, and say what happens when an account is full. In `AGENTS.md`, update the formal model section and the notes on Bluetooth events and stale events. Verify that the commands in both files run as written and that `grep -rn "asis-\|Fixes\|bt_logout_event" README.md AGENTS.md tla test vending_machine.X` finds nothing.

## 6. Final checks

One commit with the ticked tasks. Any fix these checks lead to gets its own commit first.

- [ ] 6.1 Run `make -C test`, `make -C test sanitize` and `make -C test check-project`, and verify that all pass.
- [ ] 6.2 Run the XC8 compile check, `make -C test xc8`, and verify that only the expected messages appear. Record the program size before and after.
- [ ] 6.3 Run `tla/run.sh` and compare each changed branch of `machine_step()` and `bt_task()` with its action in `tla/`. Verify that every case gives its expected result and no branch differs.

## 7. Manual checks on the board

- [ ] 7.1 Insert two coins, buy item 1, and during dispensing insert another coin and log in from the phone. Look for: `Saved $20` after dispensing, and `BAL` answers 20 more than before.
- [ ] 7.2 Insert two coins, buy item 1, and during dispensing log in and then disconnect the phone. Look for: `Cash $10` after dispensing.
- [ ] 7.3 Buy from an account with the buttons, and during dispensing disconnect, reconnect and log in. Look for: the machine stays in account mode, and `BAL` answers the balance.
- [ ] 7.4 From the phone, send `BUY,1` twice as fast as the app allows, with enough balance for both. Look for: one item, one charge, and `BUSY` for the second.
