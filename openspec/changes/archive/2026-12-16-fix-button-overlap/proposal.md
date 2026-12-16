# Proposal

## Why

When two buttons overlap, `read_button()` reports the one still held down as a new press. Holding OK and tapping an item therefore buys that item the moment the item button is released, although OK was never pressed again. The reverse also fails: while a lower-numbered button is held or stuck, every higher-numbered one, including OK, is ignored.

## What Changes

- Track the five buttons separately, so only a button that has just gone down is reported. Single presses behave as before.
- Add tests for overlapping presses, in the button module and through the state machine.
- Record the button wiring, what the bought modules look like, and how to check their output level, which has not been measured yet.

The firmware keeps treating a high input as pressed. The hardware is not at hand, so this stays an assumption with a board check in `tasks.md`.

Out of scope: renaming `buttons_init()` or changing its types to match the original module description, and what each machine state does with a button.

## Capabilities

### New Capabilities

- `button-input`: how presses of the four item buttons and the OK button are read, debounced and reported.

### Modified Capabilities

None.

## Impact

- **Firmware:** `vending_machine.X/button.c` only. `button.h` keeps its functions, and `machine.c` does not change.
- **Tests:** `test/test_button.c` and `test/test_machine.c` gain tests. The existing ones stay valid.
- **Docs:** the wiring section of `README.md` and the header comment of `button.c`.
- **MPLAB X project:** no new files.
