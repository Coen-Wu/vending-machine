# button-input Specification

## Purpose

Turns the four item buttons and the OK button into single, debounced press events that the rest of the machine can act on without waiting.

## Requirements

### Requirement: Button numbering and inputs
The machine SHALL read item buttons 1 to 4 from RB2 to RB5 and the OK button from RA4, treating a high level as pressed. It SHALL report them as 1 to 4 and 5, and report 0 when there is no new press.

#### Scenario: Each button has its own number
- **WHEN** one of RB2, RB3, RB4, RB5 or RA4 goes high and stays high past the debounce time
- **THEN** 1, 2, 3, 4 or 5 is reported, respectively

#### Scenario: Nothing pressed
- **WHEN** all five inputs stay low
- **THEN** 0 is reported every time

### Requirement: Debounce
A change in which buttons are down SHALL count only after the five inputs have stayed unchanged for 30 ms. Any change during that time SHALL restart it.

#### Scenario: Not yet stable
- **WHEN** a button has been down for 29 ms
- **THEN** 0 is reported

#### Scenario: Stable
- **WHEN** a button has been down for 30 ms without a change
- **THEN** its number is reported

#### Scenario: Contact bounces
- **WHEN** a button goes down, opens briefly after 20 ms and closes again
- **THEN** it is reported 30 ms after it last closed, and only once

### Requirement: One report per press
Each press SHALL be reported exactly once. A button that stays down SHALL NOT be reported again until it has been released and pressed again, whatever the other buttons do. Releasing a button SHALL NOT be reported.

#### Scenario: Holding a button
- **WHEN** a button is reported and then held down
- **THEN** 0 is reported until it is released and pressed again

#### Scenario: Pressing again
- **WHEN** a reported button is released past the debounce time and pressed again
- **THEN** it is reported a second time

#### Scenario: Another button is tapped meanwhile
- **WHEN** OK is held down, and item button 1 is pressed and then released
- **THEN** 5 is reported once, then 1 once, and nothing when item button 1 is released

### Requirement: A held button does not block the others
A button that is held down or stuck SHALL NOT prevent a new press of any other button from being reported.

#### Scenario: OK while an item button is held
- **WHEN** item button 1 is held down after being reported, and OK is pressed
- **THEN** 5 is reported

### Requirement: Simultaneous presses
When several buttons become pressed together, only the one with the lowest number SHALL be reported. The others SHALL be ignored until they are released and pressed again.

#### Scenario: Two buttons together
- **WHEN** item buttons 2 and 4 go down less than 30 ms apart and stay down
- **THEN** 2 is reported once and 4 is not reported

### Requirement: Reading does not wait
Reading the buttons SHALL return immediately, without waiting for a release or for the debounce time, so that the servos and Bluetooth keep running.

#### Scenario: Button held down
- **WHEN** the buttons are read while one is held down or bouncing
- **THEN** the reading returns at once and the rest of the machine continues
