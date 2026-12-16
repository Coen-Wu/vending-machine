# AGENTS.md

This file provides guidance to AI coding agents when working with code in this repository.

Vending machine firmware for a PIC18F4520 (internal oscillator, 8 MHz), written in C99 for Microchip XC8. Four independent MPLAB X projects:

- `vending_machine.X/`: the actual firmware.
- `servo_test.X/`: a standalone single-file program for tuning the dispenser gates on hardware. Edit the parameters at the top of its `main.c` (`MODE`, `TEST_SLOT`, pulse widths), reflash, and carry the tuned values over by hand: pulse widths to `vending_machine.X/servo.c`, step times to `servo.h`. They share no code, and they currently differ: `servo_test` still has the older dispense sequence, rear gate widths and step times.
- `hm10_test.X/`: a standalone single-file program that sends AT commands to the HM-10 over the machine's normal wiring and shows the replies on the LCD. The buttons are described at the top of its `main.c`.
- `wire_test.X/`: a standalone single-file program that finds missing and loose wires on the board; the header comment of its `main.c` explains the method and what it cannot detect. It has its own copy of the pin map and gate positions, so update it when those change in `vending_machine.X`. Its `configurations.xml` keeps the same flash range settings as `vending_machine.X`.

## Branches

- `main` is the stable version used for demos. Never commit to it or open a feature pull request against it. It only receives merges from `develop`, when the user decides that a tested `develop` is ready to demo.
- `develop` is where feature development lands. Start every branch from an up-to-date `origin/develop` and open its pull request against `develop`. GitHub defaults to `main`, so set the base explicitly: `gh pr create --base develop`.
- Name branches by type, like the commits: `feature/...`, `fix/...`, `docs/...`, `chore/...`.

## OpenSpec workflow

Plan new features, behaviour changes and larger tooling or refactoring work as an OpenSpec change before writing code. Small edits that change no behaviour, such as documentation fixes, do not need one.

- `openspec/specs/` describes how the machine behaves today, one folder per capability. It covers only what past changes have specified, so a missing spec does not mean missing behaviour.
- `openspec/changes/<name>/` holds one planned change: `proposal.md`, `design.md`, `tasks.md` and its spec updates in `specs/`. A change that leaves the machine's behaviour as it is sets `skip_specs: true` in its `.openspec.yaml` instead of adding specs.
- `openspec/config.yaml` holds the project's rules for writing and applying changes. Edit the rules there rather than repeating them here.

Each step has a skill in `.agents/skills/`; they need the `openspec` CLI. Start with `openspec` when unsure which one fits.

1. **Explore** (`openspec-explore`, optional): think the problem through without writing code.
2. **Propose** (`openspec-propose`): write the proposal, specs, design and tasks, then stop for the user to review them. Use `openspec-update-change` to revise them.
3. **Apply** (`openspec-apply-change`): once the user decides to implement, commit the planning files on their own, then work through `tasks.md` test first, in small commits, ticking tasks as they are done. Leave board checks unticked until the user has done them.
4. **Archive** (`openspec-archive-change`): when the change is finished, merge its spec updates into `openspec/specs/` and move it to `openspec/changes/archive/`. Do not move the folder by hand.

## Build

The projects are normally built and flashed from MPLAB X (XC8 v4.00, PICkit 4). There is no linter.

The committed `nbproject/Makefile-*.mk` files are generated on Windows (`SHELL=cmd.exe`, `C:\` paths), so plain `make` does not work on macOS/Linux. To check that `vending_machine.X` compiles with XC8, run:

```bash
make -C test xc8
```

It compiles in `build/xc8/` and fails on a compile error, on firmware that does not fit, and on any message except the two expected ones: `tmr1_load` duplicated (advisory 1510), and "never called" (520) for `account_name`. If a change makes another message unavoidable, add it to `test/check_xc8.sh` and to this list. The default paths are those of XC8 v4.00 and device pack 1.6.159 on macOS; set `XC8_CC` and `XC8_DFP` for other locations.

The MPLAB project reserves `0x7DC0`-`0x7FFF` and programs only `0`-`0x7DBF`, because PICkit 4 skipped constants placed at the top of flash. Keep those two settings and `-mreserve` in `test/check_xc8.sh` together.

`servo_test.X`, `hm10_test.X` and `wire_test.X` are not covered by that command. Compile them by hand (replace the name), inside `build/` because XC8 drops intermediates in the current directory:

```bash
mkdir -p build/servo_test && (cd build/servo_test && /Applications/microchip/xc8/v4.00/bin/xc8-cc -mcpu=18F4520 -mdfp=/Applications/microchip/mplabx/v6.20/packs/Microchip/PIC18Fxxxx_DFP/1.6.159/xc8 -std=c99 -O0 -mwarn=-3 -o servo_test.elf ../../servo_test.X/*.c)
mkdir -p build/wire_test && (cd build/wire_test && /Applications/microchip/xc8/v4.00/bin/xc8-cc -mcpu=18F4520 -mdfp=/Applications/microchip/mplabx/v6.20/packs/Microchip/PIC18Fxxxx_DFP/1.6.159/xc8 -std=c99 -O0 -mwarn=-3 -mreserve=rom@0x7DC0:0x7FFF -o wire_test.elf ../../wire_test.X/*.c)
```

A new `.c` file must also be added to the MPLAB project (`nbproject/configurations.xml`, which MPLAB X uses to regenerate the makefiles); the XC8 check globs, so it won't reveal a missing entry. `make -C test check-project` does: it compares the `.c` and `.h` files with that list.

## Tests

Unit tests in `test/` use Unity (ThrowTheSwitch). They compile the firmware modules with the computer's own C compiler and run there, without XC8 or the board:

```bash
make -C test                # all tests
make -C test test_button    # one test program
make -C test sanitize       # all tests, with address and undefined-behaviour checks
```

- `test/fake/xc.h` replaces `<xc.h>`: registers are plain variables and nothing happens by itself, so tests set pins and call the `*_isr()` functions directly. Add registers there when a module needs a new one.
- `advance_ms()` in `test/clock.h` moves time by calling `timer0_isr()`, so modules run against the real `millis()`.
- `test/unity/` is an unmodified copy of Unity v2.7.0; do not edit it.
- The fake `xc.h` models the data EEPROM (`fake_eeprom[]`); every other register is a plain variable.
- Module statics persist within a test program; `setUp()`, which Unity runs before every test, must bring the module back to a known state.
- To add a test program, list it in `TESTS` and its firmware sources in `SRC_test_xxx` in `test/Makefile`. Each test function also needs a `RUN_TEST()` line in that file's `main()`; an "unused function" warning means one is missing.
- `EXTRA_CFLAGS` adds compiler flags. Changing flags does not trigger a rebuild, so add `-B`: `make -B -C test EXTRA_CFLAGS=-Werror`. On macOS use `EXTRA_CFLAGS="-Werror -Wno-deprecated-declarations"`, because Apple's headers mark `sprintf` as deprecated.
- Servo tests use the step times from `servo.h` and compare gate positions with the resting position, so retuning the gates does not break them.

Not covered: `main.c` (hardware setup only) and `isr.c`. `test_machine.c` uses its own fake LCD, Bluetooth and account functions, so it does not test those modules; `bt.c` is tested in `test_bt.c`, together with the real `account.c`. Host `int` is 32-bit while the PIC's is 16-bit, so overflow bugs do not show up here. Real timing, interrupt races and wiring still have to be checked on the board.

### Formal model (TLA+)

`tla/` models the design and TLC checks it against every interleaving of coins, phone commands, dispensing and the main loop, which the unit tests cannot cover. Each level must implement the one above: `Ledger` (money is conserved), `Design` (the state diagram), `Firmware` (main loop, interrupts and event flags, with one module per C file). `tla/README.md` describes the files, cases and limits.

```bash
tla/run.sh                  # all cases, about 4 minutes
tla/run.sh firmware-cap9    # one case
```

It needs Java and `tla2tools.jar`, taken from the VS Code TLA+ extension unless `TLA2TOOLS` gives its path. It exits non-zero if a case does not give its expected result. CI does not run it.

- `Firmware` implements `Design`, and every case is expected to pass. That depends on four things in the C code, listed at the top of `Firmware.tla`: coins are credited first, money that `account_add()` refuses stays in `credit`, the login state comes from `account_is_logged_in()`, and `bt_task()` waits while a `BUY` is pending.
- The model is written by hand, so nothing detects that it no longer matches the C code. When a change affects states, money, logins, Bluetooth events, coin counting or when dispensing starts and ends, update the matching module in the same change and run `tla/run.sh`. Change `Design.tla` only when the intended behaviour changes.
- If TLC finds a counterexample, reproduce it as a failing test in `test/` before fixing the code.
- A pass covers only the small bounds in `run.sh`, and not power loss or real timing. Do not weaken a property or a bound just to make a case pass.

### CI

GitHub Actions (`.github/workflows/ci.yml`) runs these on Linux for every pull request, whatever its base branch, and for every push to `main` or `develop`:

| Job | Step | Command |
|---|---|---|
| Host tests | Unit tests | `make -C test EXTRA_CFLAGS="-Werror -Wno-error=format-overflow"` |
| Host tests | Sanitizers | `make -C test sanitize` |
| Host tests | MPLAB X file list | `make -C test check-project` |
| XC8 compile | Compile firmware | `make -C test xc8` |

`format-overflow` stays a warning because gcc cannot tell that `sel` is only 1-4 and expects `Item %u sold out` to overflow its LCD buffer. Read that warning when you change LCD text; the sanitizers catch an overflow only if a test reaches it.

The XC8 job downloads the compiler and device pack from Microchip, or takes them from the cache. If its download or unpack step fails, the problem is not in the code. Their versions and checksums are in the workflow; keep the versions the same as in the Build section.

### Test first

For any new behaviour or bug fix in firmware logic:

1. Write a test in `test/` for the wanted behaviour, run it, and check that it fails for the expected reason. For a bug, the test must reproduce the bug.
2. Write the smallest change that makes it pass.
3. Clean up with `make -C test` passing, then run the XC8 compile check, `make -C test xc8`, and `tla/run.sh` if the change affects what the model covers.

If a change deliberately alters tested behaviour, update the test first. Never weaken or delete a test just to make it pass. Logic that a test cannot call, such as code in `main.c` or `isr.c`, must first be moved somewhere it can, without changing what it does.

Exempt: things only the board can show (timing, interrupt races, wiring, gate tuning values), `servo_test.X/`, `hm10_test.X/` and `wire_test.X/`. Say what to check on the board instead.

## Architecture

`main.c` only sets up the hardware and then calls `machine_step()` forever. `machine.c` holds the logic: a non-blocking five-state machine (`ST_IDLE`, `ST_CASH`, `ST_ACCOUNT`, `ST_SEND`, `ST_ADMIN`), where one `machine_step()` is one pass of the main loop. `machine_init()` must come after `interrupts_enable()`, because it calls `millis()`. Each peripheral module exposes an init function plus polled functions that `machine.c` calls; modules never call back into `machine.c`, except that `bt.c` uses `machine_is_busy()` to answer `BUSY` while dispensing. There is no cancel or refund. `README.md` has a Mermaid diagram of the transitions; update it when they change.

Behaviour that spans modules:

- Cash `credit` lives in `machine.c` RAM and survives a timeout back to IDLE. Logging in, from IDLE, CASH or ADMIN, moves it into the account. Each coin is worth $10.
- Each slot has a front gate (motors 0-3, CLOSED at rest) and a rear gate (motors 4-7, OPEN at rest). `servo_dispense(slot)` runs front OPEN, front CLOSED, rear CLOSED, rear OPEN. `servo_set()` takes a motor number, not a slot.
- At power-on `servo_update()` starts one motor every `SERVO_START_MS` to limit the current. Until all eight run (about 4 s), `servo_busy()` is 1 and `servo_dispense()` refuses, but `servo_is_busy()` is 0.
- Payment is deducted before `servo_dispense()`; stock is decremented when dispensing finishes. A phone `BUY` is already paid for when `bt_buy_event()` reports it, so `machine.c` must dispense it or refund it.
- During `ST_SEND` the loop only runs `servo_update()` and `bt_task()`: phone commands are still answered, but coins, buttons and Bluetooth events wait until it ends. Because `sensor_coin_take()` also re-arms INT0 after its 100 ms lockout, a second coin inserted while dispensing is lost.
- Event functions (`read_button`, `sensor_coin_take`, `bt_*_event`) report each event once and consume it. The loop reads buttons even when it ignores them, to discard stale presses. Coins are credited right after `sensor_coin_take()`, before any branch that could leave them behind; money that `account_add()` refuses stays in `credit`.
- `bt.c` changes the login state as soon as it handles a command, while `machine.c` sees events later. So a login event only says that somebody logged in; whether anybody is logged in now comes from `account_is_logged_in()`, and there is no logout event. After charging a `BUY`, `bt_task()` handles no more input until `bt_buy_event()` has taken it.
- `ST_ADMIN` opens only from the idle screen, by blocking the RB1 beam long, long, short (`admin_pattern()`). Restocking there is the only way `stock` grows after power-on. `stock` and `sold` are RAM only.
- The reaction game after a paid item is a phase (`game`) on top of IDLE, CASH or ACCOUNT, not a state. `draw_screen()` and `show_temp()` end it, and `game_step()` runs last in the pass, so customer actions always come first. A prize goes through `ST_SEND` with `send_free` set: no charge, no `sold`, no next game.
- Temporary messages go through `show_temp()`, which returns to `draw_screen()` on a timer. Call it after `enter()`, since `enter()` clears the active message and redraws.

### Interrupts and timing

`isr.c` holds the only ISRs (IPEN=1, two priorities) and dispatches to `*_isr()` functions in the modules:

- High: Timer1 (servo PWM, timing critical) and INT0 (coin; INT0 is always high priority on PIC18).
- Low: Timer0 (1 ms tick behind `millis()`) and UART RX.

Constraints that follow from this:

- `millis()` masks only low-priority interrupts and unconditionally re-enables them. Never call it from a high-priority ISR (it can read a half-updated tick) or before `interrupts_enable()`. `servo_set()` and `sensor_coin_take()` do the same with GIEH.
- Keep high-priority ISRs very short; any delay there, or long GIEH-off sections in the main loop, shows up as servo jitter.
- Time everything in the main loop with `millis()` and unsigned subtraction (`now - t0 >= X`), not `__delay_ms()`. Short LCD writes are the exception.
- Servo PWM splits the 20 ms period into eight 2.5 ms slots, one servo each, at 0.5 us per Timer1 tick. The widest pulse (2400 us) leaves only 100 us before the next slot, so `servo_isr()` has little room to grow.

### Pins

| Pins | Use |
|---|---|
| RB0 | Coin IR sensor, INT0, active low |
| RB1 | IR beam sensor for the reaction game and admin mode, polled, active low (INT1 not enabled) |
| RB2-RB5, RA4 | Item buttons 1-4, confirm (5); 3-pin button modules, active high |
| RC0-RC3 | Front gate servos for slots 1-4 |
| RA0-RA3 | Rear gate servos for slots 1-4 |
| RC6/RC7 | HM-10 Bluetooth, EUSART 9600 8N1 |
| RD0-RD3, RD4, RD5 | LCD 1602 D4-D7, RS, E (RW tied to GND, write only) |

Ports are shared between modules, so each init must change only its own `TRIS`/`LAT` bits.

Config bits and `board_init()` in `config.h` are compiled only where `CONFIG_DEFINE_BITS` is defined before the include, which must be `main.c` alone.

## Status and conventions

- Commit titles follow Conventional Commits without a scope, at most 50 characters including the type: `fix: keep selection when a tick lands mid-pass`, not `fix(machine): ...`. Put details in the body.
- `bt.c` and `account.c` are owned by a teammate (林勁博); their headers document the phone commands and the interface.
- Each changed EEPROM byte blocks the main loop for about 4 ms, so use the `account.h` functions from the main loop only. Changing `EE_INIT_MARK` wipes every account.
- Comments are in Traditional Chinese (English in `bt.c` and `account.c`), and each module's `.c`/`.h` header comment documents its wiring and design reasons; keep them in sync with the code. LCD text is English ASCII, at most 16 characters per line (`char[17]` buffers for `sprintf`).
- Item numbers are 1-4 in `machine.c` selection (`sel`, 0 = none) and buttons, but servo slots and the `price`/`stock` arrays are 0-3.
