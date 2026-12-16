# Proposal

## Why

CI builds the firmware modules with gcc and a fake `xc.h`, and never compiles `main.c`, `isr.c` or `bt.c`. A pull request can be green while the firmware does not build, and this is noticed only when someone opens MPLAB X or runs the compile check by hand.

## What Changes

- Add `make -C test xc8`, which compiles `vending_machine.X/` with XC8 for the PIC18F4520 and fails on a compile error, on firmware that does not fit, and on any compiler message beyond the three expected ones.
- Add a second CI job that installs XC8 v4.00 and the PIC18 device pack 1.6.159 on Linux and runs that command, on the same events as the current job.
- Replace the long compile command in `AGENTS.md` with the new one, and remove the notes saying that CI does not compile with XC8.

Out of scope:

- Compiling `servo_test.X/`.
- Building a `.hex` file to flash or publish. Flashing still goes through MPLAB X.
- Making the check required before merging, which only the repository owner can do.

## Capabilities

### New Capabilities

None. The machine behaves the same, so the change sets `skip_specs: true`.

### Modified Capabilities

None.

## Impact

- **New file:** `test/check_xc8.sh`.
- **Changed files:** `test/Makefile`, `.github/workflows/ci.yml`, `AGENTS.md`, `README.md`.
- **Firmware:** no change.
- **Dependencies:** CI downloads about 130 MB from Microchip when its cache is empty. The compiler is used under Microchip's licence, which the team has to accept for this use (see `design.md`).
- **Actions minutes:** one more short job per run, on a private repository.
