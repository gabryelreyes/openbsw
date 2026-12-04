<!--
 *******************************************************************************
  Copyright (c) 2026 Accenture

  This program and the accompanying materials are made available under the
  terms of the Apache License Version 2.0 which is available at
  https://www.apache.org/licenses/LICENSE-2.0

  SPDX-License-Identifier: Apache-2.0
 *******************************************************************************
-->

---
name: port-platform
description: Port Eclipse OpenBSW to a new MCU, chip family or board. Scaffolds the MCU port (platforms/<mcu>) and the board port (executables/referenceApp/platforms/<board>), guides the developer step by step through the porting guide, and checks which steps are done. Use whenever someone wants to add or bring up a new microcontroller, SoC, evaluation board or custom ECU, add a BSP, asks what is missing or what to do next in a port, or wants a port verified, even if they never say "port".
---

# Port OpenBSW to a New Platform

Authoritative source: the porting guide. Read the page for the port at hand before acting; if
this file and the guide disagree, the guide wins.

| Page | Covers |
| --- | --- |
| [index.rst](doc/dev/platforms/porting/index.rst) | layers, interfaces, order of the steps |
| [mcu.rst](doc/dev/platforms/porting/mcu.rst) | MCU port: file tree, build system, CI, steps |
| [board.rst](doc/dev/platforms/porting/board.rst) | board port: file tree, startup, build system, CI, steps |

This file does not repeat the file trees and tables of the guide, because a copy would drift.

```
intake ─► scaffold ─► check ─► guide ─► developer works ─┐
                        ▲                                 │
                        └─────────────────────────────────┘
```

The developer writes the drivers and brings up the hardware. You scaffold, say what is next
and verify. Write driver code only when asked: it needs the reference manual and the board, and
register code that merely compiles is harder to spot than a marked stub.

## 1. Intake

Take these from the request. Ask once, in one question, for whatever is missing.

| Value | Meaning | Example |
| --- | --- | --- |
| `<mcu>` | MCU port folder, value of `OPENBSW_PLATFORM` | `stm32` |
| `<chip>` | chip of the family | `stm32g474re` |
| `<soc>` | Bazel SoC constraint | `stm32g4` |
| `<board>` | board folder | `nucleo_g474re` |
| CPU core | decides the RTOS port and the toolchain flags | Cortex-M4F |
| closest port | the port to copy | `stm32` + `nucleo_g474re` (compact), `s32k1xx` + `s32k148evb` (complete) |

- `platforms/<mcu>` exists: board only. Follow `board.rst` and leave the MCU port alone.
- The toolchain flags are fixed to Cortex-M4F. For another core, tell the developer up front
  that the toolchain step of `mcu.rst` comes first and the firmware will not link before it.

## 2. Scaffold

Follow "Steps" of `mcu.rst` (1 to 4), then of `board.rst` (1 to 3), including the "Build System
Changes" and "CI Changes" tables of both pages.

- **Copy the closest port and rename it.** The existing ports are the tested templates, and
  build files are easier to adapt than to write.
- **Reduce copied driver bodies to stubs** that keep the interface signatures. Mark each stub:
  `// TODO(port-platform): <what to implement>`. The check counts these markers to tell a
  skeleton from a finished driver; an unmarked stub looks finished.
- **Do not invent vendor code.** Register headers, startup code and the linker script of
  another chip are placeholders: keep them so the firmware links, and mark them.
- **Set every `PLATFORM_SUPPORT_*` to `OFF`**, and the matching Bazel feature flags to `false`.
  Features are enabled one at a time after bring-up, so every failure has one cause.
- **Edit CMake and Bazel together.** CI builds both; a port that exists in one only fails there.
- **Only add to shared files** (`CMakePresets.json`, `.ci/build.py`, workflows, Bazel
  platforms). Never change another port.
- **Bazel firmware platform name:** the SoC name for the first board of an SoC, the board name
  for any further one, because the name must be unique.
- **Do not commit.** Show a summary of `git status` and let the developer review.

The scaffold is done when the check shows `mcu-1`, `mcu-2` and `board-1` to `board-3` as PASS
and `mcu-4` as TODO, the unit-test preset builds and the firmware links. Build the two presets
the way CI does, inside the development container (see [README.md](README.md#getting-started)):

```bash
python3 .ci/build.py --preset tests-<mcu>-debug --platform linux --cxxid gcc --cxxstd 17 --config Debug
python3 .ci/build.py --preset <board>-freertos --platform arm --cxxid gcc --cxxstd 17 --config RelWithDebInfo
```

Plain `cmake --preset` does not find the ARM compiler in the container; `.ci/build.py` selects
it. The full `--build` of the check is for the end, it takes long.

## 3. Check

```bash
python3 tools/port_check/check.py --board <board>           # MCU + board
python3 tools/port_check/check.py --mcu <mcu> --soc <soc>   # no board yet
python3 tools/port_check/check.py --board <board> --build   # + real builds
python3 tools/port_check/check.py --all                     # every port, as CI does
```

One row per step of the guide; the `GUIDE` column names the section to read.

| Result | Meaning |
| --- | --- |
| PASS | everything the step needs is there and consistent |
| TODO | structure is there, stub markers remain |
| FAIL | missing or inconsistent; the finding names the file |
| MANUAL | cannot be checked (hardware bring-up); the developer confirms |
| KNOWN | a FAIL recorded in `tools/port_check/known.py`; not for new ports |

- The check keeps no state. Run it again instead of tracking progress yourself.
- `--build` builds the unit-test and board presets through `.ci/build.py`, runs the unit tests
  and builds the Bazel configs. It is slow, uses the development container when `cmake` is not
  installed, and rebuilds from scratch: `.ci/build.py` deletes the build directory of each
  preset first. Say so before running it. Report the toolchain line it prints.
- `--json` gives the same result for further processing. Exit code 1 means at least one FAIL.
- A finding that looks wrong usually means the guide and the repository disagree. Say so. Do
  not edit the check or `known.py` to make one port pass: fix the guide, or the check for all
  ports.
- CI runs `--all` in the `port-check` job. It finds the ports by their folders, so a new port
  needs no CI change for it, and a FAIL blocks the pull request.

## 4. Guide loop

1. Run the check.
2. Take the step named in the `Next:` line and read its guide section.
3. Tell the developer what the step needs: the files to touch and the matching file of an
   existing port to read.
4. The developer works, or asks you to.
5. Run the check again.

- One step at a time. Do not list everything that is still open.
- A feature is one loop: MCU driver with unit tests, board system and configuration, then
  `PLATFORM_SUPPORT_<X>` to `ON` and the Bazel feature flag to `true`.
- MANUAL: ask the developer whether the console prints on the terminal UART. You cannot see it.

## 5. Done

Every step is PASS, the developer confirmed the MANUAL step, `--build` is green. Report the
compiler, the presets and whether the builds ran in the development container. CI on the pushed
commit is a separate proof and the developer's to obtain.
