# admin-mode Specification

## Purpose

Lets the operator check sales and accounts and reset the stock count after refilling, without switching the machine off.

## Requirements

### Requirement: A beam pattern opens the admin menu
On the idle screen, the machine SHALL open the admin menu when the infrared beam is blocked three times: long, long, short. Long is at least 1 second, short is at most 0.4 seconds, and each gap is shorter than 2 seconds. Any other block or a longer gap SHALL restart the pattern. The menu SHALL show `1 Sales 2 Stock` and `3 Account 4 Exit`.

#### Scenario: Correct pattern
- **WHEN** the idle screen is shown and the beam is blocked for 1.2 s, 1.2 s and 0.2 s with gaps of 0.5 s
- **THEN** the screen shows `1 Sales 2 Stock` and `3 Account 4 Exit`

#### Scenario: Wrong length
- **WHEN** the beam is blocked for 1.2 s, 0.7 s and 0.2 s with gaps of 0.5 s
- **THEN** the idle screen stays

#### Scenario: Gap too long
- **WHEN** the beam is blocked long, long, then left free for 2 s before a short block
- **THEN** the idle screen stays, and the complete pattern entered afterwards opens the menu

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

### Requirement: Reset the stock to full
Button 2 in the admin menu SHALL set the stock of every item to its power-on amount and show `Restocked` and `Stock 3/3/5/5` for 3 seconds. Sold counts, credit and accounts SHALL NOT change.

#### Scenario: Sold-out item after a refill
- **WHEN** item 1 is sold out, and the operator presses button 2 in the menu and leaves it
- **THEN** item 1 can be bought three more times, then shows `Item 1 sold out`

### Requirement: Show the number of accounts
Button 3 in the admin menu SHALL show `Accounts` and the number of registered accounts out of the maximum for 3 seconds.

#### Scenario: Three accounts
- **WHEN** three accounts are registered and button 3 is pressed in the menu
- **THEN** the screen shows `Accounts` and `3 / 8`

### Requirement: Leave the menu
Button 4 in the admin menu SHALL return to the idle screen after showing `Admin mode` and `Bye`. The menu SHALL also close by itself after 60 seconds without a button press or coin. The cash credit SHALL be kept. The OK button SHALL do nothing in the menu.

#### Scenario: Exit button
- **WHEN** there is $10 credit and button 4 is pressed in the menu
- **THEN** the screen shows `Admin mode` and `Bye`, then `Insert coin` and `Credit $10`

#### Scenario: Menu left open
- **WHEN** nothing is pressed or inserted in the menu for 60 seconds
- **THEN** the idle screen is shown

### Requirement: Customers come first in admin mode
A coin inserted in admin mode SHALL be added to the cash credit without closing the menu. A phone login SHALL close the menu and continue in account mode as a login from the idle screen does.

#### Scenario: Coin in the menu
- **WHEN** a coin is inserted in the menu and the operator then leaves it
- **THEN** the idle screen shows `Credit $10`

#### Scenario: Login in the menu
- **WHEN** there is $10 credit and a customer logs in while the menu is open
- **THEN** the screen shows `Login OK` and `Saved $10`, and the machine is in account mode
