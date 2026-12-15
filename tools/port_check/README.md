<!--
 *******************************************************************************
  Copyright (c) 2026 Accenture

  This program and the accompanying materials are made available under the
  terms of the Apache License Version 2.0 which is available at
  https://www.apache.org/licenses/LICENSE-2.0

  SPDX-License-Identifier: Apache-2.0
 *******************************************************************************
-->

# Port check

Checks an MCU port (`platforms/<mcu>`) and a board port
(`executables/referenceApp/platforms/<board>`) against the steps of the
[porting guide](../../doc/dev/platforms/porting/index.rst): the file structure, and that the
CMake, Bazel and CI settings agree with each other.

```
platforms/<mcu>/  <board>/Options.cmake  CMakePresets.json
bazel/platform/   .bazelrc   .ci/build.py   .github/workflows/
        │
        ▼
     check.py ──► one result per step of the guide ──► exit code
```

It only reads files. It does not build and stores nothing; needs Python 3, no packages.

## Usage

Run from anywhere inside the repository:

```bash
python3 tools/port_check/check.py --board <board>           # MCU port of the board + board port
python3 tools/port_check/check.py --mcu <mcu>               # MCU port only
python3 tools/port_check/check.py --mcu <mcu> --soc <soc>   # MCU port, no board yet
python3 tools/port_check/check.py --all                     # every port (CI job port-check)
```

| Option | Meaning |
| --- | --- |
| `--board` | board folder; the MCU is taken from its `Options.cmake` |
| `--mcu` | MCU port folder |
| `--soc` | Bazel SoC constraint, if no board of the MCU has a Bazel platform yet; repeatable |
| `--all` | every port, found by its folder; host platforms (`posix`) are skipped |
| `--json` | JSON instead of the table |
| `--root` | repository root, if not run from inside it |

## Output

```
mcu=stm32 board=nucleo_g474re soc=stm32g4
STEP              RESULT  GUIDE
mcu-1-skeleton    PASS    mcu.rst Steps 1 (Skeleton)
...
board-4-bringup   MANUAL  board.rst Steps 4 (Bring-up)
    [MANUAL] executables/referenceApp/platforms/nucleo_g474re: cannot be checked: ...
Next: board-4-bringup - Bring-up on hardware (board.rst Steps 4 (Bring-up))
```

| Result | Meaning |
| --- | --- |
| PASS | everything the step needs is there and consistent |
| TODO | structure is there, `TODO(port-platform)` stub markers remain |
| FAIL | missing or inconsistent; the finding names the file |
| MANUAL | cannot be checked (bring-up on hardware) |

`GUIDE` names the section of the porting guide to read. `Next:` is the first step with work
left.

| Exit code | Meaning |
| --- | --- |
| 0 | no FAIL |
| 1 | at least one FAIL |
| 2 | usage error |

## Files

| File | Content |
| --- | --- |
| `check.py` | command line, table and JSON output |
| `steps.py` | the steps and what proves each of them |
| `repo.py` | read-only facts about the repository (presets, options, Bazel platforms) |
| `test/` | unit tests; they run against this repository |

```bash
python3 -m unittest discover -s tools/port_check/test -p 'test_*.py'
```

The guide is the source of truth. If a check and the guide disagree, fix the guide or the
check for all ports; do not add an exception for one port.
