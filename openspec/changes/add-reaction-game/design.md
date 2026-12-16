# Design

## Context

The game on `feature/ir` (279c961) works on the board, so its texts, times and rules are kept. Its code is rewritten for `machine.c`, which since then credits coins first, follows the real login state and has tests and a TLA+ model. `sensor_beam_blocked()` is already on `develop`.

```mermaid
stateDiagram-v2
    state "Thank you!" as T
    state "Wait for GO" as W
    state "GO!" as G
    state "Free item (SEND)" as P
    state "Result 2.5 s" as R
    T --> W : paid item
    W --> G : 1.5 to 3.5 s
    W --> R : too early
    G --> R : no record / too slow
    G --> P : record
```

Any customer action leads from the first three straight back to normal operation.

## Goals / Non-Goals

**Goals:**

- A prize never changes credit, balances or sold counts.
- At most one prize for each paid item.
- No customer action waits for the game.

**Non-Goals:**

- Millisecond accuracy. Every time includes the 20 ms debounce of the beam, the same for all players.

## Decisions

### The game is not a new state

It is a phase (`off`, `pending`, `wait`, `go`) that runs on top of `ST_IDLE`, `ST_CASH` or `ST_ACCOUNT`. Those states keep handling coins, buttons, logins and timeouts, and the game needs no copy of that code. This differs from `ST_ADMIN`, where the buttons mean something else.

Alternative: `ST_GAME`. It would have to repeat the handling of every event and remember where to return to.

### Whatever draws the screen ends the game

`draw_screen()` and `show_temp()` set the phase to `off`. Every customer action that matters calls one of them, so no branch can forget it. `Thank you!` sets `pending` after its `show_temp()`, and when that message expires, the game screen is shown instead of the main screen.

While `Thank you!` is shown, coins and balance events in cash and account mode do not redraw, so the game still starts. A login that replaces another one in account mode does not redraw then either, so that branch, which already clears the selection, also sets the phase to `off`.

### Run the game last in the pass

`game_step()` runs after the `switch` in `machine_step()`. If a login, coin, button or purchase was handled in this pass, the phase is already `off`. This matters most for a phone `BUY`: it is already paid for, so it must be dispensed before any prize.

The beam is read once per pass and the value is passed to both the game and `admin_pattern()`. `ready` for the pattern also requires that no game is on.

### Dispense a prize through `ST_SEND`

The prize uses `servo_dispense()` and `ST_SEND` like a purchase, so `BUSY`, stock and the return to the previous mode work without new code. A flag `send_free` makes the end of `ST_SEND` skip `sold[]` and the next game, and is cleared there.

`send_from` may now be `ST_IDLE`. The existing check treats everything except `ST_ACCOUNT` as cash, which is right here too.

The prize is given only if slot 4 has stock and `servo_busy()` is 0. Otherwise only the record is kept.

### Blink before the prize is dispensed

The blinking record is a temporary message of 7 phases, both lines on and off together. Each phase takes 300 ms, except that the last one, visible, takes 1.5 s. With slot 4 empty it is just that: a message over the current mode, then the main screen.

With a prize, the machine enters `ST_SEND` as soon as the record is set, but calls `servo_dispense()` only after the message and 1.5 seconds of the prize screen. `ST_SEND` already answers `BUSY` and makes other input wait, so nothing can take the prize away or use slot 4 in between. The prize screen is what `draw_screen()` shows in `ST_SEND` for a prize, so it stays until `Thank you!`.

The cost is that the limits of `ST_SEND` last 4.8 seconds longer: a second coin inserted in that time is lost. Alternative: keep accepting customer actions while blinking. The machine would then have to remember a prize that is still owed.

The TLA+ model needs no new step. Its `servoBusy` takes an arbitrary time, which now also stands for the blinking and the prize screen.

### Start without a record

After power-on there is no record, so the first valid reaction within 2 seconds always wins. The user chose to keep this from `feature/ir`, because a demo then always shows the prize.

Alternative: a starting record such as 0.50 s. The first player would then have to be fast, and a demo might need several purchases before anybody wins.

### Take the wait from the clock

The wait is 1500 ms plus `now % 2000`. The moment depends on when the customer pressed OK, to the millisecond, so nobody can predict it. Tests can read the wait by running until `GO!` appears.

### TLA+ model

| Level | Change |
|---|---|
| `Ledger` | None. A prize moves no money |
| `Design` | Variables `game` (a prize can be won) and `free` (the item in `SEND` is a prize). A paid dispense turns `game` on when it finishes, a prize turns it off, and it may also end at any time. New action `WinPrize` from `IDLE`, `CASH` or `ACCOUNT` to `SEND`, without changing `sold`. `Diagram` gains `IDLE` to `SEND` |
| `Firmware` | The same two variables, and the game step at the end of the pass, which may win, end or go on. It does nothing if the pass changed the mode or handled a purchase. Times and the record are not modelled |

New properties: a dispense starts without payment only if `game` was on, and no prize is given in `ADMIN`. `NeverDispenseEmptySlot` then also covers prizes. `ImplementsLedger` shows that prizes leave the money alone.

## Risks / Trade-offs

- [The first valid reaction after each power-on wins, so restarting the machine gives away an item] → Accepted, as on `feature/ir`. Only somebody with access to the power can do it, and only after a purchase.
- [A lucky guess just after `GO!` can set a record that nobody beats until power-off] → Accepted, as on `feature/ir`. `Too early!` is only meant to stop a hand that is already in the beam.
- [Prizes reduce the stock for paying customers] → Records get harder to beat, so prizes become rare. The admin menu can restock.
- [The game hides the main screen for up to 8 seconds after a purchase] → Buttons and coins work at once and end it.
- [Many existing tests expect the main screen after `Thank you!`] → Add one helper that waits until the game has ended, and change only those calls. Check in the diff that no other expectation changes.
- [Two more variables enlarge the model, which now takes about 2 minutes] → Measure the run time. If it becomes much longer, tell the user instead of lowering the bounds.
