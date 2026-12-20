# Design

## Context

See `proposal.md` for the motivation. What was found while planning:

- Microchip publishes XC8 v4.00 for Linux both as an installer and as a plain archive (`xc8-v4.00-full-install-linux-x64.tar.xz`, 98 MB). The Arch Linux package for XC8 uses the archive, by unpacking it.
- The device pack is a separate 34 MB download (`Microchip.PIC18Fxxxx_DFP.1.6.159.atpack`). XC8 needs only its `xc8/` folder.
- Both links answered without a login on 2026-12-16. Neither file has been downloaded or run on Linux yet.
- XC8 exits with 0 when there are only warnings, so its exit code alone does not reveal a new one.
- The MPLAB X project reserves `0x7DC0`-`0x7FFF` with `-mreserve=rom@0x7DC0:0x7FFF`. The command in `AGENTS.md` does not, so it would accept firmware that is slightly too big.
- `configurations.xml` names pack version 1.1.19, while `AGENTS.md` uses 1.6.159.

## Goals / Non-Goals

**Goals:**

- The same command gives the same verdict on a Mac and in CI.
- A failure to fetch the compiler is easy to tell apart from a failure in the code.

**Non-Goals:**

- Reproducing the MPLAB X build exactly. The options that matter for compiling are the same, but MPLAB X passes more.

## Decisions

### A script that both people and CI run

`test/check_xc8.sh`, called through `make -C test xc8`, compiles in `build/xc8/`. `XC8_CC` and `XC8_DFP` say where the compiler and the pack are. They default to the macOS paths now in `AGENTS.md`, and CI sets its own. The script adds the `-mreserve` option from the MPLAB X project. If the compiler or the pack is missing, it says so and fails.

It stays out of plain `make -C test`, which must keep working without XC8.

### Unexpected messages fail the check

The script prints all compiler output, then looks for `error`, `warning` and `advisory` lines and removes the three known ones, matched by message number and function name, not by line number. Anything left fails the check. An expected message that disappears is not an error.

Alternative: fail only on compile errors. That is simpler, but XC8 warnings such as a constant cut down to 8 bits are exactly what gcc on a 32-bit `int` does not show, and nobody reads the log of a green run.

### Unpack the archive instead of running the installer

CI downloads both files, checks them against SHA-256 sums written in the workflow, and unpacks them in the runner's temporary folder.

Alternatives:

- The installer with `--mode unattended`: needs `sudo` and has more ways to fail. It is the fallback if the unpacked compiler does not run.
- The `usimd/setup-xc-action` action: does this for us, but it is a little-used third-party action that would run in our job.
- A Docker image with XC8 inside: fast, but storing one in a registry comes closer to redistributing the compiler.

### A separate job with a cache

The XC8 job runs next to the existing one, so a problem at Microchip's site leaves the test results readable. Download, unpacking and compiling are separate steps, which shows at once whether the code or the download failed.

The two downloaded files are cached under a key made of their versions. The first run on `develop` fills a cache that pull requests into `develop` can use. Downloads are retried a few times.

### Versions stay fixed

XC8 v4.00 and pack 1.6.159 are the versions used locally. Upgrading is a deliberate edit of the version and checksum in the workflow, together with `AGENTS.md`.

## Risks / Trade-offs

- [The licence may not cover this use] → XC8 v4.00 is free of charge, but the licence text allows installing it on the licensee's server or a single computer, and does not mention CI runners. It also asks users to accept it before downloading. Nothing is redistributed: the cache belongs to this private repository and no image or artifact is published. The team accepted this use on 2026-12-16.
- [The unpacked compiler does not run on the runner] → Found by the first run. Try the installer next. If neither works reliably, drop the CI job and keep `make -C test xc8` as the manual check.
- [Microchip moves or removes a file] → The cache covers short outages. Otherwise the download step goes red, and the link or version is updated.
- [Linux and macOS builds of XC8 report different messages] → Compare the first run with the local output, and extend the list of expected messages only for ones that are understood.
- [CI passes but MPLAB X fails because of its older pack setting] → Not caused by this change. Whether `configurations.xml` should name 1.6.159 is a separate question for the team.
