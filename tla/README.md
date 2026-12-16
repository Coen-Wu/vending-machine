# TLA+ model of the vending machine

Three levels, each a refinement of the one above:

    Ledger      money only moves, it never vanishes or appears
      ^  Design!ImplementsLedger
    Design      the state diagram: login, coins, buying, refunds
      ^  Firmware!ImplementsDesign     (holds only with the proposed fixes)
    Firmware    vending_machine.X: main loop, interrupts, event flags

| File | Contents |
|---|---|
| `VendingDefs.tla` | constants and prices, used by every level |
| `Ledger.tla` | level 1 |
| `Design.tla` | level 2, and its mapping to `Ledger` |
| `Firmware.tla` | level 3: initial state, composition, the mapping to `Design`, and properties `Design` cannot express |
| `FirmwareVars.tla` | variables of level 3, grouped by C file |
| `Account.tla`, `Bluetooth.tla`, `CoinSensor.tla`, `Servo.tla`, `MainLoop.tla` | `account.c`, `bt.c`, `sensor.c`, `servo.c`, `machine.c` |
| `Ledger.cfg`, `Design.cfg`, `Firmware.cfg` | TLC settings for running one level directly, e.g. from VS Code |
| `run.sh`, `base.cfg.in` | runs every case with its own generated settings; does not use the `.cfg` files above |

    TLA2TOOLS=/path/to/tla2tools.jar ./run.sh               # all cases, about 2 minutes
    TLA2TOOLS=/path/to/tla2tools.jar ./run.sh asis-refine   # one case

If `TLA2TOOLS` is unset, the jar of the VS Code TLA+ extension is used. Logs and traces go
to `$OUT` (default `$TMPDIR/vending-tla`).

| Cases | Meaning | Expected |
|---|---|---|
| `ledger-*`, `design-*` | levels 1 and 2, and level 2 => level 1 | pass |
| `fixed-*` | firmware with all four fixes (listed in `Firmware.tla`) => level 2 | pass |
| `asis-*` | firmware as written | `basic`, `progress` pass; the others give a counterexample |
| `without-*` | one fix left out | counterexample |

`cap2` cases lower the account limit so that it is reached.

Limits: 2 accounts, 2 products, stock 1, up to 2 coins and 4 commands (progress: 1 coin,
3 commands). A pass is exhaustive only within these bounds. Refinement covers safety;
progress is checked separately (`Design!Progress`). `Design` lets a BLE order be refunded
at any time, not only when the item cannot be dispensed. Power loss, lost UART bytes, PWM
timing and real durations are not modelled.
