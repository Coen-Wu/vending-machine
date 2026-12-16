# Proposal

## Why

The unit tests only help if someone remembers to run them before merging. Nothing checks a pull request today, so a change that breaks the tests, or a new `.c` file missing from the MPLAB X project, is noticed only when a teammate builds.

## What Changes

- Add a GitHub Actions workflow that runs on every pull request, whatever its base branch, and on every push to `main` or `develop`.
- Run three checks on Linux:
  - the unit tests, with compiler warnings treated as errors;
  - the same tests with the address and undefined-behaviour sanitizers;
  - a comparison of the `.c` and `.h` files in `vending_machine.X/` with the list in `nbproject/configurations.xml`.
- Make each check runnable locally with one `make -C test` command.
- Describe the checks in `AGENTS.md` and `README.md`.

Out of scope:

- **Compiling with XC8 in CI.** This is the intended follow-up, as its own change. It first has to be shown that XC8 v4.00 and the PIC18 device pack install unattended on a GitHub runner and that the licence allows it. Until then the compile check in `AGENTS.md` stays a manual step.
- Making the check required before merging. Only the repository owner can change that setting.
- Checking `servo_test.X/`.

## Capabilities

### New Capabilities

None. The machine behaves the same, so the change sets `skip_specs: true`.

### Modified Capabilities

None.

## Impact

- **New files:** `.github/workflows/ci.yml` and `test/check_project.sh`.
- **Tests:** `test/Makefile` gains a variable for extra compiler flags and two targets. `make -C test` works as before.
- **Firmware:** no intended change. If gcc on Linux reports a real problem, the fix gets its own commit.
- **Dependencies:** GitHub Actions and its `actions/checkout` action. The repository is private, so runs count towards the owner's Actions minutes.
- **Merge order:** none. PR 1, which added the `test/` folder, and PR 2 are already merged into `develop`.
