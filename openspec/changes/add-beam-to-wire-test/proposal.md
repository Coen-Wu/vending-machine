# Proposal

## Why

The reaction game and admin mode added a second IR sensor, the beam on RB1, but `wire_test.X` never learned about it. The wire test checks the coin IR on RB0 and still reports "11 wires OK" when the beam's signal wire is missing or loose. AGENTS.md asks for `wire_test.X` to follow the pin map in `vending_machine.X`.

## What Changes

- `wire_test.X/main.c` probes RB1 as a twelfth automatically detected pin, named `RB1 BEAM`, the same way as RB0. A missing wire shows `OPEN RB1 BEAM`, and a wire that broke and came back shows `LOOSE RB1 BEAM` with a count, on the LCD and in the phone report.
- RB1 is an active-low input like the coin sensor. It joins the "Try" list on the second LCD line as `B`, so blocking the beam once confirms the sensor works. Blocking it never triggers a key action.
- The wire count in the texts goes from 11 to 12: `Wires OK 12+BT` on the LCD and `12 wires OK` on the phone.
- The header comment lists RB1 among the detected pins and describes the new `B` in the Try list.

Out of scope: any change to `vending_machine.X`, `servo_test.X` or `hm10_test.X`, and the existing checks for the other pins.

## Capabilities

### New Capabilities

None. `wire_test.X` is a test tool and the machine's behaviour does not change, so the change sets `skip_specs: true`.

### Modified Capabilities

None.

## Impact

- **Code:** only `wire_test.X/main.c`. No unit tests cover it (AGENTS.md exempts it). The check is a hand compile with XC8 plus a test on the board.
- **Docs:** no change outside the file. README.md and AGENTS.md describe the wire test only in general terms and point to its header comment.
- **Program size:** one more entry in `pins[]` and the per-input arrays, a few bytes.
