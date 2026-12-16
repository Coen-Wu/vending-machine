# Tasks

No firmware logic changes, so no unit test comes first. Each check is instead shown to fail on a deliberate mistake, which is then undone.

## 1. Make the checks runnable locally

One commit per task, two in total.

- [x] 1.1 In `test/Makefile`, add `EXTRA_CFLAGS` and the `sanitize` target with its own output folder, and document both in the header comment and the Tests section of `AGENTS.md`. Verify that `make -C test` and `make -C test sanitize` pass, that a test without its `RUN_TEST()` line fails with `-Werror`, and that a temporary write past the end of an LCD buffer fails `sanitize`. On macOS also pass `-Wno-deprecated-declarations` when trying `-Werror`.
- [x] 1.2 Add `test/check_project.sh` and the `check-project` target, and mention it in `AGENTS.md` where it says a new `.c` file must be added to the MPLAB project. Verify that it passes now, and that it fails and names the file both when a `.c` file is added on disk only and when an entry is listed without a file.

## 2. Add the workflow

One commit for 2.1 and 2.2. Any fix that 2.3 leads to gets its own commit.

- [x] 2.1 Add `.github/workflows/ci.yml` with the triggers, limits and three steps from `design.md`. Verify that the file is valid YAML and that each command in it runs locally from the repo root.
- [x] 2.2 Add a CI section to `AGENTS.md` (what runs, when, the local commands, and that XC8 is not covered) and a short note to the README's test section. Verify that the documented commands match the workflow.
- [x] 2.3 After the user agrees to push, open a pull request and check the run on GitHub. Verify that all three steps ran and are green, handling any gcc warning as described in `design.md`.

## 3. Final checks

One commit with the ticked tasks.

- [x] 3.1 Run `make -C test` and verify that every test program passes.
- [x] 3.2 Run the XC8 compile check from `AGENTS.md` and verify that it succeeds with only the expected messages.

There is nothing to check on the board unless 2.3 leads to a firmware fix.

## Workflow follow-up

- Propose the XC8 compile job as a separate change.
- Ask the repository owner whether the check can be made required on `main` and `develop`.
