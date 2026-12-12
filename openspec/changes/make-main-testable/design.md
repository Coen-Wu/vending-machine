# Design

## Context

See `proposal.md` for the motivation. What shapes the approach:

- `main.c` mixes hardware setup (`board_init()`, config bits, module inits) with the state machine. The state lives in `static` variables, and the loop body leaves early with `continue` while dispensing.
- `machine_is_busy()` is defined in `main.c` and declared `extern` in `bt.c`, which a teammate owns.
- `millis()` must not be called before `interrupts_enable()`, and entering the first state calls it.
- `bt.c` and `account.c` are stubs that will be replaced. Tests that depended on their contents would break when that happens.

## Goals / Non-Goals

**Goals:**

- Tests can run the state machine one pass at a time, starting from a fresh power-on state each time.
- The moved code can be reviewed as a move, not a rewrite.

**Non-Goals:**

- Restructuring the state machine or merging the code shared by CASH and ACCOUNT.
- Testing the real LCD, Bluetooth or account modules through it.

## Decisions

### A new `machine` module rather than testing `main.c` in place

`machine.h` exposes `machine_init()`, `machine_step()` and the existing `machine_is_busy()`. `main.c` keeps `board_init()`, the module inits and `while (1) machine_step();`.

Alternative: extract the function but leave it in `main.c`, and `#include "main.c"` from the test. That needs no project change, but the test would have to fake the config bits, the oscillator registers and `main()` itself. Other modules already follow the init-plus-polled-function pattern, so a new module fits better.

### Move the code unchanged, with four allowed differences

1. The loop body becomes `machine_step()`, so the `continue` in the dispensing branch becomes `return`.
2. `machine_init()` sets `credit` to 0, refills `stock`, and enters IDLE. Refilling repeats the power-on values, so it changes nothing on the board, but tests need it to start fresh.
3. The four adjustable times (`IDLE_TIMEOUT_MS` and so on) move to `machine.h`, like the servo constants in `servo.h`, so tuning them does not break tests.
4. Comments and includes are adjusted to the new files, including the stale "60 秒" comment on `last_action`, which is 120 seconds.

`machine_init()` must be called after `interrupts_enable()`, for the `millis()` reason above.

### Real timing modules, fake edges

`test_machine.c` links the real `timer0.c`, `button.c`, `sensor.c` and `servo.c`, because debounce, coin lockout and dispensing time are part of what the state machine depends on. It defines its own simple versions of:

- `lcd_show()`: records the two lines, so tests check what the customer sees. `test_lcd.c` already covers the driver.
- `bt_login_event()` / `bt_logout_event()`: return events the test queues.
- The `account.h` functions: a plain RAM balance that also counts logouts. Tests stay valid when the EEPROM version arrives.

Alternative: fake every module. Simpler, but it would miss interactions such as the second coin lost while dispensing.

Tests check screens, balances and which servo slot is busy, not the module's `static` variables.

### Tests describe current behaviour, checked by breaking the code

A refactor has no new behaviour to fail first. The first test fails because `machine.h` does not exist yet; the later ones pass as soon as they are written. To prove they can fail, each group is checked by temporarily breaking the code it covers.

## Risks / Trade-offs

- [The move changes behaviour by accident] → Review with `git diff --color-moved`, where only the four differences above should show as new, then run the tests and the board checks in `tasks.md`.
- [A teammate's MPLAB X project misses `machine.c`] → Add it to `configurations.xml` in the same commit as the move. The macOS compile check globs `*.c` and cannot catch a missing entry.
- [Tests lock in behaviour that is really a mistake] → Known oddities are listed below and the test for each kept one says so in a comment.

## Known issues kept as they are

**A selection can vanish immediately (bug).** `now` is read at the start of a pass, but `handle_button()` sets `sel_t0` with a fresh `millis()`. If the 1 ms tick lands in between, `now - sel_t0` is -1, which wraps to a huge unsigned number and looks like the 10-second timeout. The selection is cleared in the same pass and the customer has to press again. This was reproduced by running the current `main.c` on the computer with a tick placed at that point. How often it happens on the board has not been measured.

It is left out so this change stays a pure move. It should be the next change, starting with a failing test that uses this harness. Until then, tests advance time only between passes, and none of them asserts the faulty behaviour.

**Credit left in IDLE is not moved into the account at login.** Logging in from CASH transfers the credit; logging in from IDLE does not, and it is still on the machine after logout. This may be deliberate, since the credit could belong to the previous customer. A test records it as current behaviour.

**A second coin inserted while dispensing is lost.** This is already documented in `AGENTS.md` and `sensor.c`.
