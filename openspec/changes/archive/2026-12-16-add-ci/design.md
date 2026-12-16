# Design

## Context

See `proposal.md` for the motivation. What shapes the approach:

- `test/Makefile` sets `CFLAGS` with `:=`, including the include paths, so passing `CFLAGS=...` on the command line would drop them.
- Test programs are rebuilt when a source file changes, not when the compiler flags change.
- The tests have only been run with Apple clang on macOS. There they pass with warnings as errors and with both sanitizers, except that Apple's headers mark `sprintf` as deprecated. gcc on Linux has not been tried.
- Pull requests here are sometimes stacked: PR 2 was opened against PR 1's branch. Both were then merged into `develop`, not `main`.

## Goals / Non-Goals

**Goals:**

- A red check means something is wrong with the code, not with CI.
- Anyone can reproduce a failure locally with the command CI ran.

**Non-Goals:**

- Finding bugs that need the real chip: 16-bit `int` overflow, interrupt races, timing and wiring.
- Proving that the firmware compiles. `main.c`, `isr.c` and `bt.c` are not compiled by any check here.

## Decisions

### One job, three steps, all through `make`

The workflow only checks out the code and calls `make`. The steps are separate so the failing one is visible by name, and the later ones run even if an earlier one fails.

| Step | Command |
|---|---|
| Unit tests | `make -C test EXTRA_CFLAGS="-Werror -Wno-error=format-overflow"` |
| Sanitizers | `make -C test sanitize` |
| MPLAB X file list | `make -C test check-project` |

Alternative: one job per check. Each would start its own machine to do a few seconds of work, and they would not finish noticeably sooner.

### `EXTRA_CFLAGS` in the Makefile, `-Werror` only in CI

`EXTRA_CFLAGS` is empty by default and appended to `CFLAGS`. A missing `RUN_TEST()` shows up only as an "unused function" warning, so CI must fail on warnings. Locally they stay warnings: compilers differ, and the macOS `sprintf` notice would otherwise block every local run.

### Sanitizers build into their own folder

`make sanitize` calls `make` again with `-fsanitize=address,undefined -fno-sanitize-recover=all` and `OUT=../build/test-sanitize`. With a shared folder, `make` would consider the normal programs up to date and run those instead. `-fno-sanitize-recover=all` makes undefined behaviour fail the run rather than only print a message.

### A small shell script compares the file list

`check_project.sh` compares the `.c` and `.h` files on disk with the `<itemPath>` entries in `configurations.xml`, in both directions, and prints each file that is missing from either side. Entries that are not `.c` or `.h`, such as `Makefile`, are ignored. It uses only standard shell tools, so it also runs on macOS.

It stays out of plain `make -C test`, which keeps running only the unit tests.

### Run on every pull request, and on `main` and `develop`

The triggers are `pull_request` without a branch filter, so stacked pull requests are checked too, and `push` to `main` and `develop`, the two branches that pull requests are merged into. Running on every push to every branch would check most commits twice.

A new push to a pull request cancels its older run. The job has read-only access to the repository, a 10-minute limit, and a fixed Ubuntu version so that the compiler does not change unannounced.

## Risks / Trade-offs

- [gcc reports warnings that clang does not, for example about `sprintf` into the 17-byte LCD buffers] → Check whether the text can really overflow. If it can, fix it test-first in its own commit. If not, turn off only that warning, with a comment saying why. The first run reported one: `Item %u sold out` in `machine.c`. It cannot overflow, because `sel` is only 1-4, so CI keeps `format-overflow` as a warning that does not fail the run. The cost is that a real overflow in a line no test reaches would only be a warning too.
- [CI is green but the firmware does not compile] → Say so in `AGENTS.md` and keep the manual XC8 check until the follow-up change.
- [A red check does not block merging] → Agree in the team not to merge on red. The owner can make it required if the repository's plan allows it.
- [Pull requests opened earlier are not checked] → The workflow must be in the base branch. They are checked from their next run after that.
