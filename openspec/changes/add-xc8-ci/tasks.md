# Tasks

No firmware logic changes, so no unit test comes first. The check is instead shown to fail on deliberate mistakes, made on a copy.

## 1. Make the compile check one command

One commit.

- [x] 1.1 Add `test/check_xc8.sh` and the `xc8` target, and use it in the Build and Test first sections of `AGENTS.md` in place of the long command, keeping the variables and expected messages documented. Verify that it passes on the current code with the three expected messages, and that it fails for each of these: an undeclared name in `bt.c`, a constant too big for an `unsigned char`, firmware that reaches into the reserved area, and a wrong `XC8_CC` path.

## 2. Run it in CI

One commit for 2.2 and 2.3. Any fix that 2.4 leads to gets its own commit.

- [x] 2.1 Get the team's decision on using XC8 in CI under its licence (see `design.md`). Verify that the answer is recorded in `design.md`. If it is no, stop here and keep only group 1.
- [ ] 2.2 Add the XC8 job to `.github/workflows/ci.yml` with the fixed versions, checksums, cache and separate steps from `design.md`. Verify that the file is valid YAML and that both checksums match the published files.
- [x] 2.3 Update the CI section of `AGENTS.md` and the README note, which say that CI does not compile with XC8. Verify that no sentence still says so and that the documented command matches the workflow.
- [ ] 2.4 After the user agrees to push, open a pull request into `develop` and check the run. Verify that both jobs are green, that the program size matches the local result, and that a second run uses the cache.
- [ ] 2.5 Show on GitHub that the job can fail: push a compile error in `bt.c` on a throwaway branch with a draft pull request, after the user agrees. Verify that only the XC8 job goes red, then close the pull request and delete the branch.

## 3. Final checks

One commit with the ticked tasks.

- [ ] 3.1 Run `make -C test` and verify that every test program passes.
- [ ] 3.2 Run `make -C test xc8` and verify that it passes with only the expected messages.

There is nothing to check on the board, because the firmware does not change.

## Workflow follow-up

- Ask the repository owner whether both checks can be made required on `develop` and `main`.
- Ask the team which device pack version MPLAB X should use, since `configurations.xml` names 1.1.19.
