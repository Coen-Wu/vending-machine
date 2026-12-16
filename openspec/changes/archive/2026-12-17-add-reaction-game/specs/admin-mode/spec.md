# Spec Delta

## MODIFIED Requirements

### Requirement: The pattern works only on the idle screen
The machine SHALL ignore the beam in cash mode, in account mode, while dispensing, while a temporary message is shown and during the reaction game. A block or pattern that began there SHALL NOT count once the idle screen returns.

#### Scenario: Customer is using the machine
- **WHEN** the pattern is entered in cash mode or account mode
- **THEN** the mode and the screen do not change

#### Scenario: Pattern begins during a message
- **WHEN** the first long block begins while `Logged out` is shown and the rest of the pattern follows on the idle screen
- **THEN** the menu does not open

#### Scenario: Pattern during the game
- **WHEN** the beam is blocked during the reaction game after the last credit was spent
- **THEN** the block is judged by the game and does not count towards the pattern

### Requirement: Show sold items
Button 1 in the admin menu SHALL show for 3 seconds how many of each item were dispensed since power-on, for cash, account and phone purchases together. Refunded purchases and free items from the reaction game SHALL NOT count. Each count SHALL stop at 999.

#### Scenario: Sales of two items
- **WHEN** item 1 was sold twice and item 3 once since power-on, and button 1 is pressed in the menu
- **THEN** the screen shows `Sold 1:2 2:0` and `     3:1 4:0` for 3 seconds, then the menu

#### Scenario: Refunded phone purchase
- **WHEN** a phone purchase of a sold-out item is refunded
- **THEN** the sold count of that item does not change

#### Scenario: Free item
- **WHEN** a customer wins a free item from slot 4
- **THEN** the sold count of item 4 does not change
