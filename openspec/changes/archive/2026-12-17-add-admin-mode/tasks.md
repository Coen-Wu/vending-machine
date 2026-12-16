# Tasks

## 1. Update the TLA+ model

One commit. From here until group 3 the model describes the firmware this change is heading for.

- [x] 1.1 Add `ADMIN` to `Design.tla` and `MainLoop.tla` as listed in `design.md`, with the new stock property in `Design.cfg`, `Firmware.cfg` and `run.sh`, and update `tla/README.md`. Verify that `tla/run.sh` passes with unchanged bounds.
- [x] 1.2 Check in a scratch copy that the model can still fail: restock in `IDLE` and verify that the new property is violated; ignore logins in `ADMIN` and verify that `SessionMatchesState` is violated.

## 2. Beam sensor

One commit.

- [x] 2.1 Add tests to `test/test_sensor.c`: RB1 is an input after `sensor_init()`; low for 20 ms reports blocked; high for 20 ms reports free; shorter changes are ignored; coin counting is not affected. Add an empty `sensor_beam_blocked()` that returns 0 so that they compile, and verify that the blocked case fails.
- [x] 2.2 Implement `sensor_beam_blocked()`, and update the comments in `sensor.c`, `sensor.h` and `isr.c` and the RB1 rows in the pin tables of `README.md` and `AGENTS.md`. Verify that `make -C test` passes and no text still reserves RB1 for a drop sensor.

## 3. Admin mode

Three commits: 3.1 and 3.2, 3.3 and 3.4, 3.5 and 3.6.

- [x] 3.1 In `test/test_machine.c`, add a helper that blocks the beam for a given time, set RB1 to free in `setUp()`, and add tests for opening the menu (all scenarios of the first two requirements, and the limits 0.4 s, 1 s and 2 s) and leaving it (button 4, 60 s, OK does nothing, credit kept). Verify that they fail because the menu never opens.
- [x] 3.2 Add the pattern, `ST_ADMIN`, the menu screen and both exits to `machine.c`, with the times as constants in `machine.h`. Update the state list in the header comment and the state diagram in `README.md`. Verify that `make -C test` passes.
- [x] 3.3 Add tests for a coin and a login in the menu, also with credit that does not fit into the account, a login that is already gone again, and a coin restarting the 60 s. Verify that those not yet handled fail because the menu stays open or money is missing.
- [x] 3.4 Handle coins and logins in `ST_ADMIN` with the existing functions. Verify that `make -C test` passes.
- [x] 3.5 Add a fake `account_count()` and tests for buttons 1 to 3: sales by cash, account and phone, a refund, the limit of 999, restocking a sold-out item, unchanged sold counts and credit after restocking, the account count, and the return to the menu after 3 s. Verify that they fail because the menu text stays.
- [x] 3.6 Add `sold[]` and the three functions. Remove `account_count` from the expected messages in `test/check_xc8.sh` and `AGENTS.md`. Describe the admin mode in `README.md` (in Traditional Chinese: pattern, buttons, fill all slots before restocking, counts lost at power-off) and the new state in the architecture section of `AGENTS.md`. Verify that `make -C test` and `make -C test xc8` pass.

## 4. Final checks

One commit with the ticked tasks. Any fix these checks lead to gets its own commit first.

- [x] 4.1 Run `make -C test`, `make -C test sanitize` and `make -C test check-project`, and verify that all pass.
- [x] 4.2 Run the XC8 compile check, `make -C test xc8`, and verify that only the expected messages appear. Record the program size before and after. Result: 12047 bytes before, 13623 after (41.6% of flash); data 482 to 524 bytes.
- [x] 4.3 Run `tla/run.sh` and compare the `ST_ADMIN` and `ST_IDLE` branches of `machine_step()` with their actions in `tla/`. Verify that every case gives its expected result and no branch differs.

## 5. Manual checks on the board

The sensor, its wiring and the pattern already work on the board with `feature/ir`. These checks cover what is rewritten here.

- [x] 5.1 On the idle screen, block the beam long, long, short. Look for: the menu opens as easily as with `feature/ir`.
- [x] 5.2 Buy item 3, open the menu and press 1, 2 and 3. Look for: `3:1`, `Restocked`, and the right number of accounts, each followed by the menu.
- [x] 5.3 Insert a coin with the menu open, then log in from the phone. Look for: `Login OK` and `Saved $10`.
