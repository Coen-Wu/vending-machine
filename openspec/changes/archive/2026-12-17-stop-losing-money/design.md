# Design

## Context

See `proposal.md` for the five failures. They share one cause: Bluetooth commands take effect on the account at once, inside `bt_task()`, but `machine.c` hears about them later through one-slot event flags. By then the flag may describe something that is no longer true. During `ST_SEND` the gap is about 3 seconds.

```mermaid
sequenceDiagram
    participant P as Phone
    participant B as bt.c
    participant M as machine.c
    Note over M: dispensing
    P->>B: LOGIN
    B->>B: logged in
    P->>B: disconnects
    B->>B: logged out
    Note over M: dispensing ends
    B->>M: login event
    M->>M: credit moved to nobody
```

On top of that, `coins` is a local variable that several branches of `machine_step()` leave without using, and the result of `account_add()` is ignored.

This design was tried in a scratch copy. The model still implements `Design`, all five failures were gone when replayed, XC8 reported only the expected messages, and one existing unit test failed, the one whose screen text changes on purpose. The `Account full` message for a coin was not part of that trial.

## Goals / Non-Goals

**Goals:**

- Each decision about money uses the account state at that moment.
- No change for a customer whose actions do not overlap, apart from the screen text listed in the proposal.

**Non-Goals:**

- A queue of events between `bt.c` and `machine.c`.
- Combining credit and balance to pay for one item.

## Decisions

### Credit coins first, in one place

Right after `sensor_coin_take()`, add the coins to the account in `ST_ACCOUNT`, and to `credit` in other modes or when `account_add()` refuses. The branches below no longer touch coins; `ST_IDLE` only uses them to enter `ST_CASH`.

A coin also sets `last_action` there, so one arriving in the same pass as the 2-minute timeout now keeps the session open.

Outside account mode a coin goes to `credit` even if a login is already waiting. The login then moves everything at once, so `Saved $20` shows the full amount. Alternative: ask only `account_add()`, whatever the mode. It loses nothing either, but the message would leave out the coin.

### Keep money that `account_add()` refuses

Clear `credit` only when `account_add(credit)` succeeds. Add a refund that is refused to `credit`. The two login branches become one helper, so both report the result.

`account_add()` also returns 0 for an amount of 0, so the helper must not treat a login without credit as a full account.

### Ask for the login state, do not remember it

- `ST_IDLE` and `ST_CASH` accept a login event only if `account_is_logged_in()`.
- `ST_ACCOUNT` logs out when `account_is_logged_in()` is 0, or on timeout.

`bt_logout_event()` then has no purpose and is removed, with its flag. Keeping it unused would also add an XC8 "never called" message that `make -C test xc8` rejects. The login event stays, because the machine needs to know that a login is new.

Alternative: let a login clear the logout flag and the other way round. It fixes the known cases, but still keeps the same fact in two places.

### Pause phone input while a purchase is waiting

`bt_task()` stops taking bytes from the receive ring while `buy_event` is set. Nothing is dropped; the bytes wait for the next pass. `machine.c` takes the event in the next pass at the latest, because a purchase needs a login and a login leads to account mode.

This also covers refunds: no logout or login can be handled between charging and refunding, so the buyer is still the account logged in.

Alternatives:

- Answer `BUSY` while `buy_event` is set. It stops the double charge but not the misplaced refund.
- Store the buyer with the event and refund that slot. It needs a new function in `account.c` and does not stop the double charge.
- Check stock before charging. The stock belongs to `machine.c`, and a refund would still be needed when the motors are not ready.

### Clear the selection on a new login

In `ST_ACCOUNT` a login event sets `sel` to 0. The balance event that comes with every login redraws the screen. Until now a logout and login in one pass ended the session, so the old selection could not survive; now it could.

### Make the corrections permanent in the TLA+ model

| Level | Change |
|---|---|
| `Ledger` | None |
| `Design` | `CreditCoins` stores coins in the account only in account mode, otherwise in the credit |
| `Firmware` | The corrections in `Fixes` become unconditional and `Fixes` is removed, as are `logoutEv` and the variables and properties that only described the old failures (`newSessionKilled`, `NewLoginSurvives`) |

`SessionMatchesState` and `ImplementsDesign` stay and must pass. `run.sh` drops the `asis-*` and `without-*` cases, which need `Fixes`. The selection on a new login is not covered by a property, only by a unit test.

`NewLoginSurvives` can go because the stale logout it looked for no longer exists in the model. The unit test for reconnecting during dispensing guards that behaviour in the C code.

## Risks / Trade-offs

- [If `buy_event` were never taken, Bluetooth would stop for good] → The model checks that every purchase is handled (`DesignProgress`), and a unit test checks that input continues afterwards.
- [Bytes arriving during the pause could overflow the 64-byte ring] → The pause lasts one or two passes, and a pass takes tens of milliseconds at most, at about one byte per millisecond. A phone that sends many commands without waiting for replies can already overflow it today.
- [Credit that does not fit into a full account can be used by the next customer after logout] → Accepted. It needs a balance close to $9999, the screen says so, and leftover credit already works this way.
- [`test_machine.c` uses a fake Bluetooth and account, so it cannot show that the modules work together] → `test_bt.c` uses the real `account.c`, and the board checks cover the rest.
- [The fake `bt_logout_event()` also advances the clock for `tick_during_the_pass_keeps_the_selection`] → Move that to the fake `bt_login_event()`, which every mode calls before handling buttons. Check that the test still fails if `handle_button()` uses a fresh `millis()` for `sel_t0`.
