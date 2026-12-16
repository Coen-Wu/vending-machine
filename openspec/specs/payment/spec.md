# payment Specification

## Purpose

Accounts for the customer's money: every detected coin stays on the machine as cash credit, goes into an account, or pays for an item that is dispensed.

## Requirements

### Requirement: Every detected coin is credited
The machine SHALL credit $10 for every coin its sensor detects, whatever else happens at the same time. In account mode the coin SHALL go to the account that is logged in. Otherwise it SHALL go to the cash credit. Coins detected while dispensing SHALL be credited once dispensing has finished.

#### Scenario: Coin and login during a cash purchase
- **WHEN** a customer with $20 credit buys a $10 item, and during dispensing inserts a coin and logs in to an account with $0
- **THEN** the account holds $20 once dispensing has finished

#### Scenario: Coin and logout together
- **WHEN** a coin is detected and the phone logs out before the machine handles either
- **THEN** the machine shows $10 credit after the logout

#### Scenario: Coin and phone purchase together
- **WHEN** a coin is detected and a phone purchase arrives before the machine handles either
- **THEN** the item is dispensed and the account receives the $10

### Requirement: Login moves the credit into the account
When a customer logs in, the machine SHALL move the whole cash credit into the account and show the amount as `Saved $<amount>`. With no credit it SHALL show only `Login OK`.

#### Scenario: Login with credit
- **WHEN** there is $10 credit, in cash mode or on the idle screen, and a customer logs in
- **THEN** the account gains $10, the credit becomes $0, and the screen shows `Login OK` and `Saved $10`

#### Scenario: Login without credit
- **WHEN** there is no credit and a customer logs in
- **THEN** the screen shows `Login OK` with an empty second line

### Requirement: Money that does not fit stays on the machine
An account holds at most $9999. Credit, a coin or a refund that would exceed this SHALL stay on the machine as cash credit, in full. When this happens to credit or a coin, the machine SHALL show `Account full`.

#### Scenario: Credit does not fit
- **WHEN** there is $10 credit and a customer logs in to an account holding $9990
- **THEN** the balance stays $9990, the screen shows `Login OK` and `Account full`, and the $10 is shown as credit after logout

#### Scenario: Coin does not fit
- **WHEN** a coin is inserted in account mode and the account holds $9990
- **THEN** the balance stays $9990, the screen shows `Account full` and `Credit $10`, and the $10 is shown as credit after logout

### Requirement: One phone purchase at a time
After charging a phone purchase, the machine SHALL dispense or refund it before it handles another phone command. A purchase that arrives while an item is being dispensed SHALL be answered `BUSY` and SHALL NOT be charged.

#### Scenario: Two purchases at once
- **WHEN** an account with $20 sends `BUY,3` twice back to back
- **THEN** the first is charged and dispensed, the second is answered `BUSY`, and the balance is $10

### Requirement: Refunds go to the buyer
When a charged phone purchase cannot be dispensed, the machine SHALL return its price to the account that paid, even if a logout or another login arrives right behind the purchase.

#### Scenario: Logout right behind the purchase
- **WHEN** an account with $10 sends `BUY,3` for a sold-out item, followed at once by `LOGOUT`
- **THEN** the account still holds $10, and the machine logs out

#### Scenario: Another login right behind the purchase
- **WHEN** account A with $10 sends `BUY,3` for a sold-out item, followed at once by a login to account B with $0
- **THEN** A holds $10 and B holds $0
