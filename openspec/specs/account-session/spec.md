# account-session Specification

## Purpose

Keeps the mode the machine shows in step with the account that is really logged in, also when the phone connects and disconnects while the machine is busy.

## Requirements

### Requirement: Account mode needs a login
The machine SHALL enter account mode only while an account is logged in. Outside dispensing, it SHALL leave account mode as soon as nobody is logged in, and show `Logged out`.

#### Scenario: Login and disconnect during a cash purchase
- **WHEN** a customer has $10 credit left after a cash purchase, and the phone logs in and disconnects again during dispensing
- **THEN** the machine returns to cash mode with $10 credit

#### Scenario: Logout in account mode
- **WHEN** the phone logs out or disconnects in account mode
- **THEN** the machine shows `Logged out` and returns to the idle screen

#### Scenario: Logout during an account purchase
- **WHEN** the phone logs out while an account purchase is being dispensed
- **THEN** dispensing finishes first, then the machine shows `Logged out`

### Requirement: The latest login counts
A login that was answered `OK` SHALL stay logged in until the phone logs out or disconnects afterwards, another account logs in, or nothing is done for 2 minutes. An earlier logout SHALL NOT end it.

#### Scenario: Reconnecting during an account purchase
- **WHEN** the phone disconnects and logs in again while an account purchase is being dispensed
- **THEN** the machine is in account mode with that account after dispensing

### Requirement: A new login starts without a selection
When a login arrives in account mode, the machine SHALL clear the selected item and SHALL NOT change its mode.

#### Scenario: Another account logs in
- **WHEN** account A has selected item 1 and account B logs in
- **THEN** the machine shows B's balance and `Select item`, and pressing OK buys nothing
