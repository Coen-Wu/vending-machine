# Tasks

`wire_test.X` has no unit tests (AGENTS.md exempts it), so there is no failing test to write first. The checks are an XC8 compile and the board.

## 1. Probe RB1 in the wire test

One commit for 1.1 to 1.3: the pin list, the input handling and the texts only make sense together.

- [ ] 1.1 In `wire_test.X/main.c`, add `{&PORTB, &LATB, &TRISB, 0x02, "RB1 BEAM"}` to `pins[]` after the confirm key, and set `PIN_COUNT` to 12, `INPUT_COUNT` to 7 and `PIN_LCD` to 7, leaving `PIN_OK_KEY` at 5. Verify that the item keys still map to motors `k - 1` and `k + 3` and that no other code uses a literal LCD index.
- [ ] 1.2 Invert the beam like the coin sensor (active low) and set `key_event` only for indices 1 to `PIN_OK_KEY`. Add `B` to the Try list (`label[]` = `"C1234KB"`, template `"Try -------"`). Verify by reading `monitor_step()` and `draw_ok()` that a blocked beam marks `B` as seen and never sets `key_event`.
- [ ] 1.3 Change the wire count texts to 12 (`Wires OK 12+BT`, `12 wires OK`), and update the header comment: RB1 in the auto-detected list with the count 12, and `B` explained in the Try line. Verify with `grep -n "11" wire_test.X/main.c` that no stale count is left, and that every LCD string is at most 16 characters.

## 2. Final checks

One commit with the ticked tasks. Any fix these checks lead to gets its own commit first.

- [ ] 2.1 Compile `wire_test.X` by hand with the command in AGENTS.md (or the XC8 that CI downloads, on Linux) and verify that it builds with no new warnings.
- [ ] 2.2 Run `make -C test` and verify that every test program still passes (nothing in `vending_machine.X` changed).
- [ ] 2.3 Run the XC8 compile check `make -C test xc8` and verify that it succeeds with only the two expected messages.

## 3. Manual checks on the board

- [ ] 3.1 Flash `wire_test.X` with everything connected. Look for: `Wires OK 12+BT`, `B` in the Try line, and a phone report of `12 wires OK`. If `OPEN RB1 BEAM` shows while the wire is connected, stop and revisit the probe for RB1 (see the risk in `design.md`).
- [ ] 3.2 Block and unblock the beam once. Look for: `B` changes to `-`, and no motor moves.
- [ ] 3.3 Unplug the beam's OUT wire, then plug it back in. Look for: `OPEN RB1 BEAM` while unplugged, then `LOOSE RB1 BEAM` with `Count 1`; the confirm key clears it.
- [ ] 3.4 Recheck the old pins: unplug the coin OUT wire and one button wire. Look for: `OPEN RB0 COIN` and the right `OPEN RB.. KEY..`, so moving the indices broke nothing; item keys 1-4 still move their own front and rear gates.

## Workflow follow-up

- Reflash `vending_machine.X` after the board checks.
- Archive the change with `openspec-archive-change` once the board checks are done, in the same pull request as the code.
