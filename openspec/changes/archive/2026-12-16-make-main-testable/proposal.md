# Proposal

## Why

The state machine that handles money, timeouts and login sits inside `while (1)` in `main.c`, so no test can reach it. It is the part where a mistake costs a customer money, and the test-first rule in `AGENTS.md` cannot be followed there until the logic is callable.

## What Changes

- Move the state machine out of `main.c` into a new module, `machine.c` / `machine.h`, that runs one pass per call.
- Reduce `main.c` to hardware setup and an endless loop that calls the new module.
- Add `test/test_machine.c`, covering purchases, refusals, timeouts, login/logout and dispensing as they work today.
- Add the new files to the MPLAB X project and update `AGENTS.md`.

The machine behaves the same before and after: same screens, prices, timeouts and button handling.

Out of scope: fixing the selection bug described in `design.md`, implementing `bt.c` or `account.c`, and testing `isr.c`.

## Capabilities

### New Capabilities

None. This is a refactor plus tests, so the change sets `skip_specs: true`.

### Modified Capabilities

None.

## Impact

- **Firmware:** `vending_machine.X/main.c` shrinks; `machine.c` and `machine.h` are new. No other module changes. `machine_is_busy()` keeps its name and signature, so the interface `bt.c` relies on is unaffected.
- **MPLAB X project:** `nbproject/configurations.xml` lists two more files. Teammates need to pull this before building, or the link fails.
- **Tests:** `test/Makefile` gains one test program.
- **Merge conflicts:** any unmerged work that edits the state machine in `main.c` will conflict.
