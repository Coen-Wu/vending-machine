# reaction-game Specification

## Purpose

Offers the customer a short reaction game after each purchase, with a free item for a new record, without delaying anybody who wants to buy.

## Requirements

### Requirement: A game follows each purchase
After a paid item has been dispensed and `Thank you!` has been shown, the machine SHALL show `Bonus game!` and `Block beam on GO`. After a varying wait of 1.5 to 3.5 seconds it SHALL show `GO!`. This applies to cash, account and phone purchases. A free item SHALL NOT start another game.

#### Scenario: Game after a cash purchase
- **WHEN** a cash purchase has been dispensed and `Thank you!` disappears
- **THEN** the screen shows `Bonus game!` and `Block beam on GO`, and `GO!` 1.5 to 3.5 seconds later

#### Scenario: No game after a prize
- **WHEN** a free item has been dispensed and `Thank you!` disappears
- **THEN** the main screen is shown

### Requirement: Reactions are judged by time
The machine SHALL measure the time from `GO!` until the beam is blocked. A beam that is already blocked before `GO!` SHALL show `Too early!` and `Wait for GO`. No block within 2 seconds SHALL show `Too slow!`. A valid time that is not a record SHALL be shown with the record. Each result SHALL be shown for 2.5 seconds, then the main screen.

#### Scenario: Not a record
- **WHEN** the record is 0.30 s and the beam is blocked 0.42 s after `GO!`
- **THEN** the screen shows `Time 0.42s` and `Best 0.30s`, and nothing is dispensed

#### Scenario: Hand already in the beam
- **WHEN** the beam is blocked when the game starts, or before `GO!`
- **THEN** the screen shows `Too early!`, and the record does not change

#### Scenario: No reaction
- **WHEN** the beam is not blocked within 2 seconds after `GO!`
- **THEN** the screen shows `Too slow!`

### Requirement: A record wins a free item
A valid time shorter than every earlier one since power-on SHALL become the record. The machine SHALL then blink `Congratulations!` and `New Record <time>` together four times, the last time staying for 1.5 seconds. If slot 4 has stock, it SHALL next show `Enjoy Item #4` and `for Free!`, and after 1.5 seconds dispense one item from it without charging anybody. The first valid time after power-on SHALL be a record.

#### Scenario: New record
- **WHEN** the record is 0.42 s, the customer has $10 credit and blocks the beam 0.30 s after `GO!`
- **THEN** `Congratulations!` and `New Record 0.30s` blink, then the screen shows `Enjoy Item #4` and `for Free!`, slot 4 starts to dispense one item 1.5 s later while that screen stays, the credit stays $10, and the stock of item 4 is one lower

#### Scenario: Same time again
- **WHEN** the beam is blocked exactly as fast as the record
- **THEN** it is not a new record

#### Scenario: Slot 4 is empty
- **WHEN** item 4 is sold out and the customer sets a new record
- **THEN** `Congratulations!` and the new record blink, then the main screen is shown, nothing is dispensed, and the record is kept

### Requirement: Customers come before the game
A coin, an item selection, a login, a logout or a phone purchase SHALL end the game, or cancel it if it has not started, and SHALL be handled as usual. If it arrives at the same moment as a winning block, it SHALL come first and no prize SHALL be given. A coin during `Thank you!` outside the idle screen only adds credit and leaves the game to start.

#### Scenario: Buying again
- **WHEN** the customer has credit left and presses button 3 during the game
- **THEN** item 3 is selected, and blocking the beam afterwards does nothing

#### Scenario: Phone purchase during the game
- **WHEN** a phone purchase arrives in the same moment as a winning block
- **THEN** the purchased item is dispensed and no prize is given

### Requirement: A prize is dispensed like a purchase
From the moment a prize is won until it has been dispensed, a phone purchase SHALL be answered `BUSY` and not charged. Afterwards the machine SHALL show `Thank you!` and return to the mode it was in: account mode if it was there, otherwise cash mode with credit or the idle screen without.

#### Scenario: Phone purchase while a prize is dispensed
- **WHEN** the phone sends `BUY,3` while the record blinks, before the gates move or the free item is being dispensed
- **THEN** it is answered `BUSY`, and the balance does not change

#### Scenario: Prize from the idle screen
- **WHEN** the customer has spent all credit and wins a free item
- **THEN** the machine shows `Thank you!` after dispensing, then the idle screen
