#!/usr/bin/env python3
# *******************************************************************************
# Copyright (c) 2026 Accenture
#
# This program and the accompanying materials are made available under the
# terms of the Apache License Version 2.0 which is available at
# https://www.apache.org/licenses/LICENSE-2.0
#
# SPDX-License-Identifier: Apache-2.0
# *******************************************************************************

"""Check which steps of the porting guide are done for an MCU port and a board port.

    check.py --board <board>            MCU port of the board and the board port
    check.py --mcu <mcu>                MCU port only
    check.py --mcu <mcu> --soc <soc>    MCU port without a board yet
    check.py --board <board> --build    also run the preset and Bazel builds and the unit tests
    check.py --all                      every port of the repository, as the CI job does

Nothing is stored: the result is derived from the repository on every run.
Exit code: 0 no FAIL, 1 at least one FAIL, 2 usage error.
"""

import argparse
import json
import sys
from dataclasses import dataclass
from pathlib import Path

from build import run_builds, toolchain_info
from known import KNOWN_FILE, KNOWN_FINDINGS
from repo import BOARDS_DIR, HOST_PLATFORMS, MCUS_DIR, Repo, find_root
from steps import (
    STEPS,
    Context,
    Finding,
    Result,
    Step,
    board_dir,
    boards,
    boards_of,
    fail,
    mcu_dir,
)


BUILD_STEP = Step("build", "Builds and unit tests", "AGENTS.md (Verification Steps)", None)


@dataclass(frozen=True)
class StepResult:
    step: Step
    result: Result
    findings: list


def resolve_context(repo: Repo, mcu, board, socs) -> Context:
    """Fill in what was not given: the MCU from the board's Options.cmake, the SoC
    constraints from the Bazel firmware platforms of the board(s)."""
    if not mcu:
        mcu = repo.options(board).get("OPENBSW_PLATFORM", "")
        if not mcu:
            raise ValueError(
                f"{board_dir(board)}/Options.cmake not found or without OPENBSW_PLATFORM; "
                "pass --mcu"
            )
    ctx = Context(mcu, board or None, tuple(socs))
    if not socs:
        # A new board has no Bazel platform yet: then the MCU port is judged by the SoCs of
        # the boards that already use it.
        found = _socs(repo, boards(repo, ctx)) or _socs(repo, boards_of(repo, mcu))
        ctx = Context(mcu, board or None, tuple(sorted(found)))
    return ctx


def _socs(repo: Repo, board_names) -> set:
    found = set()
    for name in board_names:
        for platform in repo.firmware_platforms(name):
            for constraint in platform.constraint_values:
                if "/constraints/soc:" in constraint:
                    found.add(constraint.rsplit(":", 1)[1])
    return found


def run(repo: Repo, ctx: Context) -> list:
    results = []
    for step in STEPS:
        is_board_step = step.id.startswith("board-")
        if is_board_step and not ctx.board:
            continue
        directory = board_dir(ctx.board) if is_board_step else mcu_dir(ctx)
        if not repo.exists(directory):
            findings = [Finding(Result.FAIL, "not found", directory)]
        else:
            try:
                findings = step.check(repo, ctx)
            except Exception as error:  # a broken check must not hide the other steps
                findings = [Finding(Result.FAIL, f"internal error in the check: {error!r}")]
        result = max((f.result for f in findings), default=Result.PASS)
        results.append(StepResult(step, result, findings))
    return results


def all_ports(repo: Repo) -> list:
    """(mcu, board) of every port of the repository; board is None for an MCU port that no
    board uses. Ports are found by their folders, so a new port is checked without a CI
    change."""
    ports = []
    for options in repo.glob(f"{BOARDS_DIR}/*/Options.cmake"):
        board = options.split("/")[-2]
        mcu = repo.options(board).get("OPENBSW_PLATFORM") or None
        if mcu not in HOST_PLATFORMS:
            ports.append((mcu, board))
    used = {mcu for mcu, _ in ports}
    for cmake in repo.glob(f"{MCUS_DIR}/*/CMakeLists.txt"):
        mcu = cmake.split("/")[-2]
        if mcu not in HOST_PLATFORMS and mcu not in used:
            ports.append((mcu, None))
    return ports


def apply_known(results: list, ctx: Context, known: dict = None) -> list:
    """Turn the findings recorded in known.py into KNOWN. A record without a finding is a
    FAIL, so that the record is removed together with the inconsistency."""
    known = KNOWN_FINDINGS if known is None else known
    records = known.get(ctx.board or ctx.mcu, {})
    applied = []
    for r in results:
        needles = list(records.get(r.step.id, ()))
        findings = []
        for finding in r.findings:
            hit = next(
                (n for n in needles if finding.result == Result.FAIL and n in finding.message),
                None,
            )
            if hit is None:
                findings.append(finding)
            else:
                needles.remove(hit)
                findings.append(Finding(Result.KNOWN, finding.message, finding.path))
        findings += [
            fail(f'the known finding "{n}" of {r.step.id} is gone: remove the record', KNOWN_FILE)
            for n in needles
        ]
        result = max((f.result for f in findings), default=Result.PASS)
        applied.append(StepResult(r.step, result, findings))
    return applied


def render_table(results: list) -> str:
    width = max(len(r.step.id) for r in results)
    lines = [f"{'STEP':<{width}}  RESULT  GUIDE"]
    for r in results:
        lines.append(f"{r.step.id:<{width}}  {r.result.name:<6}  {r.step.guide}")
        for finding in r.findings:
            where = f"{finding.path}: " if finding.path else ""
            lines.append(f"    [{finding.result.name}] {where}{finding.message}")
    # A MANUAL step stays MANUAL forever, so it is only "next" once no work is left.
    todo = next((r for r in results if r.result in (Result.FAIL, Result.TODO)), None)
    todo = todo or next((r for r in results if r.result == Result.MANUAL), None)
    if todo is None:
        lines.append("Next: nothing, every step is PASS")
    else:
        lines.append(f"Next: {todo.step.id} - {todo.step.title} ({todo.step.guide})")
    return "\n".join(lines)


def _steps_json(results: list) -> list:
    return [
        {
            "id": r.step.id,
            "title": r.step.title,
            "result": r.result.name,
            "guide": r.step.guide,
            "findings": [
                {"result": f.result.name, "message": f.message, "path": f.path}
                for f in r.findings
            ],
        }
        for r in results
    ]


def render_json(results: list) -> str:
    return json.dumps(_steps_json(results), indent=2)


def _header(ctx: Context) -> str:
    return f"mcu={ctx.mcu} board={ctx.board or '-'} soc={','.join(ctx.socs) or '-'}"


def _failed(results: list) -> bool:
    return any(r.result == Result.FAIL for r in results)


def check_all(repo: Repo, as_json: bool) -> int:
    """Check every port. One port that cannot be resolved does not hide the others."""
    checked, errors = [], []
    for mcu, board in all_ports(repo):
        try:
            ctx = resolve_context(repo, mcu, board, [])
        except ValueError as error:
            errors.append(str(error))
            continue
        checked.append((ctx, apply_known(run(repo, ctx), ctx)))
    bad = [ctx.board or ctx.mcu for ctx, results in checked if _failed(results)]
    if as_json:
        print(
            json.dumps(
                [
                    {
                        "mcu": ctx.mcu,
                        "board": ctx.board,
                        "soc": list(ctx.socs),
                        "steps": _steps_json(results),
                    }
                    for ctx, results in checked
                ],
                indent=2,
            )
        )
    else:
        for ctx, results in checked:
            print(_header(ctx))
            print(render_table(results))
            print()
        names = ": " + ", ".join(bad) if bad else ""
        print(f"Ports: {len(checked)} checked, {len(bad)} with FAIL{names}")
    for error in errors:
        print(f"error: {error}", file=sys.stderr)
    if not checked and not errors:
        print("error: no port found", file=sys.stderr)
        return 1
    return 1 if bad or errors else 0


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--mcu", help="MCU port folder below platforms/")
    parser.add_argument("--board", help="board folder below executables/referenceApp/platforms/")
    parser.add_argument("--soc", action="append", default=[], help="Bazel SoC constraint")
    parser.add_argument("--all", action="store_true",
                        help="check every port of the repository (no --mcu, --board, --soc, "
                        "--build)")
    parser.add_argument("--root", help="repository root (default: found from the cwd)")
    parser.add_argument("--json", action="store_true", help="print JSON instead of a table")
    parser.add_argument("--build", action="store_true",
                        help="also build the presets and Bazel configs and run the unit tests "
                        "(slow; uses the development container if cmake is not installed)")
    try:
        args = parser.parse_args(argv)
    except SystemExit as error:
        return 2 if error.code else 0
    one_port = args.mcu or args.board
    if args.all == bool(one_port) or (args.all and (args.soc or args.build)):
        parser.print_usage(sys.stderr)
        print("error: pass --mcu, --board or both, or --all alone", file=sys.stderr)
        return 2
    try:
        root = Path(args.root) if args.root else _default_root()
        repo = Repo(root)
        if args.all:
            return check_all(repo, args.json)
        ctx = resolve_context(repo, args.mcu, args.board, args.soc)
    except (FileNotFoundError, ValueError) as error:
        print(f"error: {error}", file=sys.stderr)
        return 2
    results = apply_known(run(repo, ctx), ctx)
    if args.build:
        findings = [Finding(Result.PASS, "toolchain: " + toolchain_info(repo))]
        findings += run_builds(repo, ctx)
        result = max(f.result for f in findings)
        results.append(StepResult(BUILD_STEP, result, findings))
    if args.json:
        print(render_json(results))
    else:
        print(_header(ctx))
        print(render_table(results))
    return 1 if _failed(results) else 0


def _default_root() -> Path:
    try:
        return find_root(Path.cwd())
    except FileNotFoundError:
        return find_root(Path(__file__).resolve())


if __name__ == "__main__":
    sys.exit(main())
