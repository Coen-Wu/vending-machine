# Proposal

## Why

After refilling the machine, the only way to reset its stock count is to switch it off, which also erases the customer's credit. There is also no way to see how many items were sold. A first version of an admin mode exists on `feature/ir`, but it was written for the old `main.c` and cannot be merged into `develop`.

## What Changes

- A second infrared sensor on RB1 reports whether its beam is blocked.
- On the idle screen, blocking the beam long, long, short opens an admin menu on the LCD.
- The item buttons then show the number of items sold, set the stock back to full, show the number of accounts, or leave the menu.
- The menu closes after 60 seconds without use, or when a customer logs in from the phone.
- Coins inserted in admin mode become credit, as on the idle screen.
- The TLA+ model gains the admin mode and restocking.

Differences from `feature/ir`:

- Sold counts stop at 999, so the LCD line cannot overflow.
- Logging in from the menu follows the current rules for credit that does not fit into the account.

RB1 was reserved for a future drop sensor. This change uses it, so a drop sensor would need another pin.

Out of scope:

- The reaction game, which will be a separate change using the same sensor.
- A password, changing prices, and viewing or changing balances and accounts.
- Keeping sold counts or stock after power-off.
- Checking RB1 in `wire_test.X`.

## Capabilities

### New Capabilities

- `admin-mode`: how the operator opens and leaves the admin menu, and what it shows and changes.

### Modified Capabilities

None. Coins and logins in admin mode follow the existing `payment` and `account-session` requirements.

## Impact

- **Hardware:** one infrared module on RB1, output low while the beam is blocked.
- **Firmware:** `sensor.c`, `sensor.h`, `machine.c` and `machine.h`. Comments about RB1 in `isr.c`. `bt.c` and `account.c` are not changed.
- **Tests:** `test/test_sensor.c` and `test/test_machine.c`.
- **Model:** `tla/`.
- **Docs:** `README.md` (usage, state diagram, wiring) and `AGENTS.md` (architecture, pins, expected XC8 messages).
- **MPLAB X project:** no new files.
