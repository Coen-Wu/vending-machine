# Design

## Context

`machine.c` on `develop` is a four-state machine with tests and a TLA+ model. The admin mode on `feature/ir` (279c961) was written before both existed, so its behaviour is reused but its code is rewritten. `sensor_beam_blocked()` in its `sensor.c` can be taken over almost unchanged. The user has tested that branch on the board and it works, so the sensor level (low while blocked), the 20 ms debounce and the pattern times are kept as they are.

```mermaid
stateDiagram-v2
    IDLE --> ADMIN : beam pattern
    ADMIN --> IDLE : button 4 / 60 s
    ADMIN --> ACCOUNT : login
```

The other states and arrows stay as they are.

## Goals / Non-Goals

**Goals:**

- Admin mode has no path that moves money, except crediting coins and logging in, which use the existing functions.
- The sensor function knows nothing about the admin pattern, so the reaction game can use it too.

**Non-Goals:**

- Real protection against unauthorised use.
- Measuring the beam in an interrupt.

## Decisions

### Poll RB1 instead of using INT1

`sensor_beam_blocked()` reads RB1 on each pass and accepts a level after it has been stable for 20 ms, like the buttons. The pattern is measured in tenths of seconds, so polling is fast enough, and an interrupt would add to servo jitter.

`sensor_init()` sets only `TRISB1`. `ADCON1` already makes the pin digital, which the RB0 and button inputs also rely on.

### Admin mode is a new state, `ST_ADMIN`

It is entered only from `ST_IDLE`, so nobody is logged in and no purchase is under way. In a pass where a login, coin or button also arrives, that comes first and the pattern is dropped.

Existing functions do the rest:

- `credit_coins()` already sends coins to `credit` outside account mode, restarts the timeout and redraws the screen.
- A login uses the same check (`bt_login_event() && account_is_logged_in()`) and `login_with_credit()` as `ST_IDLE`.
- `show_temp()` returns to the menu by itself. As elsewhere, buttons are ignored while a message is shown, so the operator waits up to 3 seconds between queries.

Alternative: a flag on top of `ST_IDLE`. Every idle branch would then need to check it.

### Recognise the pattern in `machine.c`

A small function gets the beam level, the time and whether the idle screen is free. It counts correct blocks (0 to 2) and measures each block when it ends. A block counts only if it also began on a free idle screen. `enter()` and `machine_init()` reset the count.

A wrong block resets the count to 0 and is not reused as the start of a new pattern. This is simpler to explain: after a mistake, start again.

Alternative: a separate `admin.c`. The state, credit and stock it needs are private to `machine.c`, so it would need new interfaces for about 60 lines.

### Count sales when dispensing finishes

`sold[]` increases next to the `stock[]` decrement at the end of `ST_SEND`. All purchases pass through there and refunds never do. Counts stay in RAM: saving them would cost EEPROM writes of about 4 ms per byte that block the main loop, and the stock is lost at power-off as well.

The count stops at 999 because `Sold 1:999 2:999` is exactly 16 characters.

### TLA+ model

| Level | Change |
|---|---|
| `Ledger` | None |
| `Design` | New mode `ADMIN` in `TypeOK` and `Diagram`; actions to open and close it and to restock; `OpenAccount` also from `ADMIN`. New property: stock only increases in `ADMIN` |
| `Firmware` | `MainLoop` gets the `ADMIN` branch: login, restock, exit or timeout. The pattern may complete in any idle pass without login, coin or button. Sensor timing and queries are not modelled |

`ImplementsDesign`, `SessionMatchesState` and `DesignProgress` must still pass with the same bounds.

## Risks / Trade-offs

- [Anyone who knows the pattern can open the menu] → Accepted. It cannot give away items or money. The worst case is a wrong stock count: an empty slot is then charged without an item.
- [Restocking sets the count, whatever is really in the slots] → Document in `README.md` that all four slots must be filled first.
- [With RB1 unconnected, the floating input could imitate the pattern] → Unlikely, because three blocks of the right lengths are needed, and harmless because of the timeout. A module is expected to be connected; `README.md` says so.
- [`account_count()` is now used, so its "never called" message disappears] → Remove it from `test/check_xc8.sh` and `AGENTS.md`, so the check stays strict.
- [A new state enlarges the model] → Compare the run time of `tla/run.sh` with the 2 minutes stated in `AGENTS.md` and update the text if needed.
