# Tasks

## 1. Move the state machine into its own module

One commit for 1.1 to 1.4: the test cannot build without the module, and the MPLAB X project and `AGENTS.md` must match the move.

- [x] 1.1 Add `test/test_machine.c` with the fake LCD, Bluetooth and account functions, helpers to press buttons, insert coins and run passes for a number of milliseconds, and one test that the power-on screen is "Insert coin" / "or BT login". Add it to `test/Makefile` with `machine.c button.c sensor.c servo.c timer0.c`. Verify that `make -C test test_machine` fails only because the machine module does not exist.
- [x] 1.2 Create `machine.h` and `machine.c` by moving the state machine out of `main.c`, with only the four differences listed in `design.md`, and reduce `main.c` to setup plus the loop. Verify that `make -C test test_machine` passes and `git diff --color-moved` shows no other changed logic.
- [x] 1.3 Add `machine.h` and `machine.c` to `vending_machine.X/nbproject/configurations.xml`. Verify that both are listed and that the XC8 compile check in `AGENTS.md` gives only the two expected messages.
- [x] 1.4 Update `AGENTS.md`: the architecture section (what `main.c` and `machine.c` do, `machine_init()` after `interrupts_enable()`), the "Not covered" paragraph, and the test-first note about `main.c`. Verify that no remaining sentence places the state machine in `main.c`.

## 2. Cover current behaviour with tests

One commit per task, five in total.

For each task, verify that the tests pass, then temporarily break the code they cover and confirm that they fail.

- [x] 2.1 Cash purchase: a coin adds $10 and shows the cash screen; selecting shows the item and price, and can be changed before OK; OK deducts the price and runs only that slot's servo; the machine returns to IDLE at zero credit and to CASH otherwise.
- [x] 2.2 Refusals: not enough money and sold out (after five sales) show their messages, take no money and run no servo; OK without a selection does nothing; buttons are ignored while a message is showing.
- [x] 2.3 Timeouts: a selection clears after `SELECT_TIMEOUT_MS`; CASH returns to IDLE after `IDLE_TIMEOUT_MS` with the credit kept; a button then resumes CASH without selecting an item; a coin or button restarts the idle time; messages disappear after their display time. Check both sides of each limit.
- [x] 2.4 Account: login from CASH moves the credit into the account; login from IDLE leaves leftover credit on the machine (comment it as current behaviour); coins go to the account; a purchase deducts from the account and returns to ACCOUNT; logout and the idle timeout both log out; a logout event received before login is discarded.
- [x] 2.5 Dispensing: a button pressed and released has no effect; one coin inserted is counted afterwards and a second is lost (comment it as a known limit); login and logout events wait until it ends; `machine_is_busy()` is 1 only while dispensing.

## 3. Final checks

One commit with the ticked tasks and the program size. Any fix these checks lead to gets its own commit first.

- [x] 3.1 Run `make -C test` and verify that every test program passes.
- [x] 3.2 Run the XC8 compile check from `AGENTS.md` and verify that it succeeds with only the expected messages. Note the program size next to the size before the change (6084 bytes). Result: 6096 bytes, 12 more.

## 4. Manual checks on the board

- [ ] 4.1 Open the project in MPLAB X, build and flash it. Look for: `machine.c` in the project tree, no link errors, the "Insert coin" screen after power-on, and the motors starting one at a time.
- [ ] 4.2 Buy one item from each slot with coins. Look for: only the right slot moves, its front gate and then its rear gate open and close, one item drops, the screens and remaining credit are correct, and the servos do not jitter while idle or while the LCD updates.
- [ ] 4.3 Leave a selection for 10 seconds and leave credit for 2 minutes. Look for: the selection clears, then the machine shows "Insert coin" with the credit still there.
