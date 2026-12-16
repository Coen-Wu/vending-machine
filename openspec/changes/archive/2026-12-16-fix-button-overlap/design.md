# Design

## Context

See `proposal.md` for the motivation. `read_raw()` returns one number, the lowest button that is down, and the debounce code compares that number with the last stable one. Any difference that is not 0 counts as a press. With two buttons down, letting go of one changes the number to the other, which looks the same as a press.

Reports when the real `button.c` is run on the computer, with each step held for 200 ms:

| Step | Now | Wanted |
|---|---|---|
| Press OK and hold | 5 | 5 |
| Press item 1 | 1 | 1 |
| Release item 1, OK still held | **5, buys item 1** | nothing |
| Press item 1 and hold | 1 | 1 |
| Press OK | **nothing** | 5 |

## Wiring

The buttons are a set of five big coloured push-button modules (yellow, green, blue, black, red), sold as "5色大按鍵按鈕模組", model 1427. Each has three pins, marked on the board:

| Module pin | Connect to |
|---|---|
| VCC | The same supply as the PIC |
| GND | PIC ground |
| OUT | RB2, RB3, RB4, RB5 for items 1 to 4; RA4 for OK |

Each module already carries one resistor, which looks like a 103 (10 kOhm) in the photos. That is the "external resistor" in the original description, so none has to be added. The PIC's internal pull-ups on PORTB stay off.

**The output level is assumed, not measured.** The code takes high as pressed. The resistor sits next to GND, which suggests a pull-down and fits that, but the photos do not show the traces, no data sheet was found, and similar modules exist in both versions. To check, with the module unpowered and a multimeter on continuity, hold the button down:

| It beeps between | Meaning |
|---|---|
| OUT and VCC | High when pressed. Nothing to change. |
| OUT and GND | Low when pressed. See the risks below. |

It must not beep between the same pins once the button is released.

## Goals / Non-Goals

**Goals:**

- A single press gives exactly the same result and timing as now.
- The pressed level stays in one place in the firmware, so it is easy to flip after the check above.

**Non-Goals:**

- Key combinations, long presses or auto-repeat.
- Making the pressed level configurable.

## Decisions

### Keep a bit per button instead of one number

`read_raw()` returns a mask, bit 0 to 4 for buttons 1 to 5. Once the mask is stable, the new presses are the bits set now that were not set in the last stable mask. The lowest of them is reported and the whole mask becomes the new stable state. A release only clears bits, so it can never be reported.

Alternative: accept a press only after all buttons have been released. It is a smaller edit and also stops the unwanted purchase, but a quick second press is lost if the first finger is still down, and one stuck button disables the whole machine.

### One debounce timer for all five buttons

The 30 ms restarts whenever any bit changes, as it does now with the number. It needs no extra RAM, and two buttons hit almost together are treated as one press of the lowest, so hitting an item and OK at once only selects.

Alternative: a timer for each button. It would accept two presses less than 30 ms apart, but takes 16 more bytes of RAM and five 32-bit comparisons per pass, and hitting an item and OK at once could buy it.

## Risks / Trade-offs

- [The modules turn out to be low when pressed] → The machine would see every button as held from power-on and react to releases instead. Flip the comparison in `read_raw()`, the `set_button()` helpers in `test_button.c` and `test_machine.c`, and the wording in the spec, `README.md`, `AGENTS.md` and the `button.c` and `button.h` comments.
- [A button that never stops bouncing, or an OUT wire that has come loose, keeps restarting the shared timer and blocks all buttons] → Accepted; that is a hardware fault, and today it can block them too.
- [Two presses less than 30 ms apart report only one] → Accepted; the customer sees the selection on the LCD before pressing OK.
