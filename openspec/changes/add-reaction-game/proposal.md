# Proposal

## Why

A small game after each purchase makes the demo more fun. It already works on the board on `feature/ir`, but it was written for the old `main.c` and cannot be merged into `develop`.

## What Changes

- After a paid item has been dispensed and `Thank you!` has been shown, a reaction game starts: block the RB1 beam as soon as `GO!` appears.
- A reaction faster than the record since power-on becomes the new record and wins a free item from slot 4, if there is one.
- Buying, inserting a coin, selecting an item or logging in ends the game at once, so it never holds up a customer.
- The admin pattern is ignored during the game, and free items are not counted as sold.
- The TLA+ model gains the free item, the first way to dispense without payment.

Kept from `feature/ir`: the other texts, times, the free slot, and that the first valid reaction after power-on always wins, because there is no record yet.

Changed from `feature/ir`:

- A record blinks `Congratulations!` and `New Record 0.30s` four times, the last time staying for 1.5 seconds. Then `Enjoy Item #4` and `for Free!` is shown, and 1.5 seconds later the prize is dispensed.
- Any other message, such as a refund, cancels a game that has not started yet.

Out of scope:

- Keeping the record after power-off, or showing and resetting it in the admin menu.
- Choosing the prize, or limiting how many are given away.
- Playing without a purchase.

## Capabilities

### New Capabilities

- `reaction-game`: when the game starts and ends, how a reaction is judged, and what a record wins.

### Modified Capabilities

- `admin-mode`: the beam pattern is also ignored during the game, and free items do not count as sold.

## Impact

- **Firmware:** `machine.c` and `machine.h`. `sensor.c`, `servo.c`, `bt.c` and `account.c` are not changed.
- **Tests:** `test/test_machine.c`. Existing tests that expect the main screen right after `Thank you!` must first let the game end.
- **Model:** `tla/`.
- **Docs:** `README.md` (usage, state diagram, RB1) and `AGENTS.md` (architecture, RB1).
- **Hardware and MPLAB X project:** nothing new.
