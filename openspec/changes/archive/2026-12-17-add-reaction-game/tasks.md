# Tasks

## 1. Update the TLA+ model

One commit. From here until group 3 the model describes the firmware this change is heading for.

- [x] 1.1 Add the game and the prize to `Design.tla`, `Firmware.tla`, `FirmwareVars.tla` and `MainLoop.tla` as listed in `design.md`, with the new properties in the `.cfg` files and `run.sh`, and update `tla/README.md`. Verify that `tla/run.sh` passes with unchanged bounds, and update the run time in `AGENTS.md` if it changed.
- [x] 1.2 Check in a scratch copy that the model can still fail: give a prize without a game, give one from an empty slot, and charge for one. Verify that a property is violated each time.

## 2. Game without a prize

Two commits: one for 2.1, one for 2.2 and 2.3.

- [x] 2.1 Read the beam once per pass in `machine_step()` and pass the value to `admin_pattern()`. Verify that `make -C test` passes without changing a test.
- [x] 2.2 In `test/test_machine.c`, add helpers that wait for `GO!`, react after a given time, and wait until the game has ended. Use the last one in existing tests that expect the main screen after a purchase. Add tests for the start after cash, account and phone purchases, the wait of 1.5 to 3.5 s, too early (also with the hand already in the beam), the limit of 2 s, time and record on the screen, every way a customer ends or cancels the game, and the admin pattern during the game. Verify that the new tests fail because no game starts.
- [x] 2.3 Add the game phases, the record and the results to `machine.c`, with the times as constants in `machine.h`. A record shows `New record!` for now. Verify that `make -C test` passes.

## 3. Free item for a record

One commit.

- [x] 3.1 Add tests for the scenarios of the prize: slot 4 runs, credit and balance unchanged, stock one lower, sold count unchanged, no second game, slot 4 empty, the same time again, the return to each of the three modes, `machine_is_busy()` during a prize, and a phone purchase in the same pass as a winning block. Verify that they fail because nothing is dispensed.
- [x] 3.2 Dispense the prize as described in `design.md`. Update the header comment of `machine.c`, `README.md` (in Traditional Chinese: how to play, prize, state diagram, RB1) and `AGENTS.md` (architecture, RB1). Verify that `make -C test` and `make -C test xc8` pass.

- [x] 3.3 After the first board test the user asked for a blinking text before the prize. Change the prize tests to expect 2.1 s of blinking without gate movement, also with a phone purchase in between, and verify that they fail because slot 4 runs at once. Then implement it as described in `design.md`, update `README.md` and the comment in `tla/Servo.tla`, and verify that `make -C test` passes.

- [x] 3.4 The user then chose new screens. Change the tests to the two screens in the spec, also with slot 4 empty, and verify that they fail because of the old texts. Then implement them as described in `design.md`, update `README.md`, and verify that `make -C test` passes.

- [x] 3.5 The user wants the prize screen to stay 1.5 s before the gates move. Change the prize tests and verify that they fail because slot 4 runs too early. Then implement it and verify that `make -C test` passes.

- [x] 3.6 The user wants the last blink to stay 1.5 s. Change the tests, also with slot 4 empty, and verify that they fail because the record disappears too early. Then implement it and verify that `make -C test` passes.

## 4. Final checks

One commit with the ticked tasks. Any fix these checks lead to gets its own commit first.

- [x] 4.1 Run `make -C test`, `make -C test sanitize` and `make -C test check-project`, and verify that all pass.
- [x] 4.2 Run the XC8 compile check, `make -C test xc8`, and verify that only the expected messages appear. Record the program size before (13623 bytes) and after. Result: 15337 bytes (46.8% of flash) with the first prize screen, 15939 bytes (48.6%) with the final ones.
- [x] 4.3 Run `tla/run.sh` and compare the game step and the end of `ST_SEND` in `machine_step()` with their actions in `tla/`. Verify that every case gives its expected result and no branch differs.

## 5. Manual checks on the board

- [x] 5.1 Buy item 3 after power-on and block the beam at `GO!`. Look for: a time that feels right, `Record! Free #4`, and one item from slot 4.
- [x] 5.2 Buy again and react slowly, then again with the hand already in the beam. Look for: `Time` and `Best`, then `Too early!`, and nothing dispensed.
- [x] 5.3 Buy with credit left over and press an item button during the game. Look for: the item is selected at once.
- [x] 5.4 Log in, buy from the phone and win a prize. Look for: `BAL` answers only the price of the purchase less.
- [x] 5.5 After a game on the idle screen, block the beam long, long, short. Look for: the admin menu still opens, and button 1 does not count the prizes.
- [x] 5.6 After power-on, win a prize. Look for: `Congratulations!` and `New Record` with the time blink four times and are easy to read, then `Enjoy Item #4`, and 1.5 s later one item from slot 4.
