# Tasks

## 1. Report only newly pressed buttons

One commit for 1.1 to 1.3: the new tests fail until the fix is in.

- [x] 1.1 Add tests to `test/test_button.c`: hold OK and tap item 1 (5, then 1, then nothing on release); hold item 1 and press OK (5 is reported); two buttons pressed together report the lowest once and the other not at all, also after the lowest is released. Verify with `make -C test test_button` that they fail because the held button is reported again or OK is not reported, and that the existing tests still pass.
- [x] 1.2 Add tests to `test/test_machine.c`: with enough credit, holding OK and tapping item 1 leaves "Item 1  $10" / "Press OK" on the screen, with no servo running and no money taken; holding item 1 and pressing OK buys item 1. Verify that both fail for the same reasons.
- [x] 1.3 Change `button.c` to keep a bit per button as described in `design.md`, and update its header comment, including what happens when presses overlap. Verify that `make -C test` passes without changes to the existing tests.

## 2. Record the wiring

One commit.

- [x] 2.1 Extend the wiring section of `README.md` (in Traditional Chinese, like the rest): the module name and model, where VCC, GND and OUT go, that no extra resistor is needed, and that "high when pressed" has not been measured yet, with the multimeter check from `design.md`. Verify that the pins and level agree with `button.c` and the pin table in `AGENTS.md`.

## 3. Final checks

One commit with the ticked tasks. Any fix these checks lead to gets its own commit first.

- [x] 3.1 Run `make -C test` and verify that every test program passes.
- [x] 3.2 Run the XC8 compile check from `AGENTS.md` and verify that it succeeds with only the two expected messages. Result: 6872 bytes, 20 more than before the change.

## 4. Manual checks on the board

- [ ] 4.1 Before wiring, measure one button module with the multimeter as described in `design.md`. Look for: a beep between OUT and VCC only while the button is held down. If it beeps between OUT and GND instead, make the changes listed under the risks in `design.md` first. Once confirmed, remove the "not measured yet" note from `README.md`.
- [ ] 4.2 Insert a coin and press each button once. Look for: items 1 to 4 show their own number and price, OK buys, and no press is missed or counted twice.
- [ ] 4.3 Insert a coin, hold OK and tap an item. Look for: the item is selected and nothing is dispensed until OK is released and pressed again. Then hold an item button and press OK. Look for: the item is dispensed.
