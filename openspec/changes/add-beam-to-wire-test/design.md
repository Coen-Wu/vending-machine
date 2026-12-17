# Design

## Context

See `proposal.md` for the motivation. In `wire_test.X/main.c`:

- `pins[]` lists the automatically detected pins in a fixed order. The index has a meaning: 0 is the coin sensor, 1-4 are item keys 1-4 (`key_event = i`, motors `k - 1` and `k + 3`), 5 is the confirm key (`PIN_OK_KEY`), and 6 onwards are the LCD pins (`PIN_LCD`), which get special handling in `probe_once()`.
- The first `INPUT_COUNT` entries also have debounce and "seen" state, and feed the Try list through `label[]` in `draw_ok()`.
- Only index 0 is inverted as active low (`if (i == 0) v = !v;`), and only index 0 is excluded from `key_event`.
- In `vending_machine.X/sensor.c`, the beam module's OUT goes low when the beam is blocked, the same as the coin module. Both are inputs on PORTB with the internal pull-ups off.

## Goals / Non-Goals

**Goals:**

- Detect a missing or loose RB1 wire with the same probe as RB0, and show RB1 in the Try list.
- Keep keys 1-4 and the confirm key on their current indices, so the key and motor code does not change.

**Non-Goals:**

- Detecting a dead IR emitter or a misaligned beam. The probe only tests that the OUT wire is connected. Blocking the beam for the Try list is the functional check.
- Sharing code or the pin map with `vending_machine.X`.

## Decisions

### Put RB1 at index 6, after the confirm key

New order: 0 coin, 1-4 keys, 5 confirm, 6 beam, 7-11 LCD. `INPUT_COUNT` becomes 7, `PIN_LCD` becomes 7 and `PIN_COUNT` becomes 12. `PIN_OK_KEY` stays 5.

Alternative: put it at index 1, next to RB0 in port order. That would shift every key index and need an offset in `handle_key()` and in the motor numbers. Putting it after the confirm key keeps all index arithmetic as it is, and the LCD pins are only referenced through `PIN_LCD`.

### Mark active-low inputs and key inputs explicitly

The inversion test becomes "coin or beam", and `key_event` is only set for indices 1 to `PIN_OK_KEY`. A blocked beam then counts as "active" for the Try list but never runs a motor test or clears the loose records.

Alternative: a per-pin flag in `pin_t`. That is cleaner if more sensors are added later, but it changes every entry for two pins. A small helper or two named indices (`PIN_COIN`, `PIN_BEAM`) is enough here.

### Try list letter `B`

`label[]` becomes `"C1234KB"` and the template `"Try -------"`, 11 characters, still within 16. The fault page fits as well: `LOOSE RB1 BEAM` is 14 characters.

## Risks / Trade-offs

- [The beam module's output may not pull back within 30 us, like RC7 did] → The coin module uses the same LM393 kind of output and works with this probe. If RB1 shows `OPEN` with the wire connected, the board check catches it, and RB1 is then treated like RC7: dropped from the probe and checked only through the Try list. That fallback is decided on the board, not up front.
- [The probe drives RB1 for a few microseconds against the module's output] → The same already happens on RB0 and the buttons, and the time is kept short for that reason.
- [Hand-kept counts drift again] → The "11"/"12" texts are written out in three places. Deriving them from `PIN_COUNT` would avoid that, but `"Wires OK 12+BT"` is a fixed LCD string; this change updates the texts and leaves them literal.
