# *******************************************************************************
# Copyright (c) 2026 Accenture
#
# This program and the accompanying materials are made available under the
# terms of the Apache License Version 2.0 which is available at
# https://www.apache.org/licenses/LICENSE-2.0
#
# SPDX-License-Identifier: Apache-2.0
# *******************************************************************************

import contextlib
import io
import json
import os
import re
import unittest
from pathlib import Path

from check import all_ports, apply_known, check_all, main, render_json, render_table, resolve_context, run
from known import KNOWN_FINDINGS
from repo import BOARDS_DIR, MARKER, Repo, find_root
from steps import STEPS, Context, Result

ROOT = find_root(Path(__file__).resolve())
R = Repo(ROOT)

PORTS = [("stm32", "nucleo_g474re"), ("stm32", "nucleo_f413zh"), ("s32k1xx", "s32k148evb")]

STM32 = "platforms/stm32"
BOARD = BOARDS_DIR + "/nucleo_g474re"
OPTIONS = BOARD + "/Options.cmake"
PRESETS = "CMakePresets.json"
BUILD_YML = ".github/workflows/build.yml"
BAZEL_YML = ".github/workflows/bazel.yml"
PLATFORMS = "bazel/platform/BUILD.bazel"
TIMER_SRC = STM32 + "/bsp/bspTimer/src/bsp/SystemTimer/SystemTimer.cpp"


# --- overlay builders: each returns {rel path: new text or None} -----------------------


def sub(rel, old, new):
    text = R.text(rel)
    assert old in text, f"{old!r} not in {rel}"
    return {rel: text.replace(old, new, 1)}


def drop_line(rel, needle):
    lines = R.text(rel).splitlines(keepends=True)
    assert any(needle in line for line in lines), f"{needle!r} not in {rel}"
    return {rel: "".join(line for line in lines if needle not in line)}


def comment_out(rel, needle):
    lines = R.text(rel).splitlines(keepends=True)
    assert any(needle in line for line in lines), f"{needle!r} not in {rel}"
    return {rel: "".join("# " + line if needle in line else line for line in lines)}


def drop_preset(kind, name):
    data = json.loads(R.text(PRESETS))
    before = len(data[kind])
    data[kind] = [p for p in data[kind] if p["name"] != name]
    assert len(data[kind]) == before - 1
    return {PRESETS: json.dumps(data)}


def drop_gate(rel, gate):
    text, count = re.subn(r"set\(\s*" + gate + r"\b[^)]*\)\n", "", R.text(rel))
    assert count == 1
    return {rel: text}


def set_gate(rel, gate, value):
    text, count = re.subn(r"(set\(\s*" + gate + r"\s+)\w+", r"\g<1>" + value, R.text(rel))
    assert count == 1
    return {rel: text}


def storage_on_both_sides():
    text = R.text(PLATFORMS)
    start = text.index('name = "stm32g4",')
    flag = text.index("features:storage=false", start)
    text = text[:flag] + "features:storage=true" + text[flag + len("features:storage=false") :]
    return {PLATFORMS: text, **set_gate(OPTIONS, "PLATFORM_SUPPORT_STORAGE", "ON")}


# (overlay, step id, result, substring of a finding, other steps allowed to change)
DEFECTS = [
    (drop_line(".bazelrc", "build:stm32g4_threadx"), "board-3-ci", Result.FAIL, ".bazelrc", ()),
    (
        set_gate(OPTIONS, "PLATFORM_SUPPORT_CAN", "OFF"),
        "board-5-features",
        Result.FAIL,
        "PLATFORM_SUPPORT_CAN",
        (),
    ),
    (
        {BOARD + "/main/linkerscript/application.ld": None},
        "board-1-skeleton",
        Result.FAIL,
        "linkerscript",
        (),
    ),
    (
        drop_preset("buildPresets", "nucleo-g474re-threadx"),
        "board-2-presets",
        Result.FAIL,
        "nucleo-g474re-threadx",
        (),
    ),
    (
        drop_preset("configurePresets", "nucleo-g474re-threadx"),
        "board-2-presets",
        Result.FAIL,
        "THREADX",
        (),
    ),
    (
        drop_gate(OPTIONS, "PLATFORM_SUPPORT_MPU"),
        "board-1-skeleton",
        Result.FAIL,
        "PLATFORM_SUPPORT_MPU",
        (),
    ),
    (
        sub(BUILD_YML, '"tests-stm32-debug", ', ""),
        "mcu-2-ci",
        Result.FAIL,
        "tests-stm32-debug",
        (),
    ),
    (
        comment_out(BAZEL_YML, "--config=stm32g4_unit_test"),
        "mcu-2-ci",
        Result.FAIL,
        "bazel.yml",
        (),
    ),
    (
        {TIMER_SRC: R.text(TIMER_SRC) + "// " + MARKER + ": implement\n"},
        "mcu-4-mandatory",
        Result.TODO,
        "bspTimer",
        (),
    ),
    ({STM32 + "/bsp/bspUart/module.spec": None}, "mcu-4-mandatory", Result.FAIL, "module.spec", ()),
    (
        {BOARD + "/main/src/main.cpp": R.text(BOARD + "/main/src/main.cpp") + "// " + MARKER + "\n"},
        "board-4-bringup",
        Result.TODO,
        "main.cpp",
        (),
    ),
    (storage_on_both_sides(), "board-5-features", Result.FAIL, "eeprom", ("mcu-6-optional",)),
    # A feature flag that is absent in the platform has its default: false.
    (
        drop_line(PLATFORMS, '"--//bazel/config/features:can=true",'),
        "board-5-features",
        Result.FAIL,
        "PLATFORM_SUPPORT_CAN",
        (),
    ),
    # CI skips a preset without telling when the platform of its entries does not fit.
    (
        sub(
            BUILD_YML,
            '- preset: "nucleo-g474re-freertos"\n            platform: "arm"',
            '- preset: "nucleo-g474re-freertos"\n            platform: "linux"',
        ),
        "board-3-ci",
        Result.FAIL,
        "arm",
        (),
    ),
    (
        sub(
            ".ci/build.py",
            'platforms=["arm"],\n        build_dir="build/nucleo-g474re-freertos"',
            'platforms=["linux"],\n        build_dir="build/nucleo-g474re-freertos"',
        ),
        "board-3-ci",
        Result.FAIL,
        "arm",
        (),
    ),
    (
        sub(
            ".ci/build.py",
            'platforms=["linux"],\n        build_dir="build/tests/stm32/Debug"',
            'platforms=["arm"],\n        build_dir="build/tests/stm32/Debug"',
        ),
        "mcu-2-ci",
        Result.FAIL,
        "linux",
        (),
    ),
]


def results(repo, mcu="stm32", board="nucleo_g474re"):
    return {r.step.id: r for r in run(repo, resolve_context(repo, mcu, board, []))}


class TestExistingPorts(unittest.TestCase):
    def test_existing_ports_pass(self):
        for mcu, board in PORTS:
            with self.subTest(board=board):
                bad = {
                    r.step.id: [f.message for f in r.findings]
                    for r in run(R, resolve_context(R, mcu, board, []))
                    if r.result in (Result.FAIL, Result.TODO)
                }
                known = KNOWN_FINDINGS.get(board, {})
                self.assertEqual(set(bad), set(known))
                for step_id, needles in known.items():
                    self.assertEqual(len(bad[step_id]), len(needles))
                    for message, needle in zip(bad[step_id], needles):
                        self.assertIn(needle, message)

    def test_existing_mcu_ports_pass_without_board(self):
        for mcu in ("stm32", "s32k1xx"):
            with self.subTest(mcu=mcu):
                res = run(R, resolve_context(R, mcu, None, []))
                self.assertTrue(res)
                self.assertTrue(all(r.step.id.startswith("mcu-") for r in res))
                self.assertEqual([r.step.id for r in res if r.result != Result.PASS], [])

    def test_bringup_is_manual(self):
        self.assertEqual(results(R)["board-4-bringup"].result, Result.MANUAL)

    def test_step_ids(self):
        self.assertEqual(
            [s.id for s in STEPS],
            [
                "mcu-1-skeleton",
                "mcu-2-ci",
                "mcu-3-vendor",
                "mcu-4-mandatory",
                "mcu-6-optional",
                "mcu-doc",
                "board-1-skeleton",
                "board-2-presets",
                "board-3-ci",
                "board-4-bringup",
                "board-5-features",
                "board-6-doc",
            ],
        )
        for step in STEPS:
            guide = step.guide.split(" ")[0]
            self.assertTrue(R.exists("doc/dev/platforms/porting/" + guide), step.guide)


class TestContext(unittest.TestCase):
    def test_context_derivation(self):
        self.assertEqual(
            resolve_context(R, None, "nucleo_f413zh", []),
            Context("stm32", "nucleo_f413zh", ("stm32f4",)),
        )

    def test_mcu_only_collects_socs_of_its_boards(self):
        self.assertEqual(resolve_context(R, "stm32", None, []).socs, ("stm32f4", "stm32g4"))

    def test_new_board_without_bazel_platform_uses_the_socs_of_its_mcu(self):
        options = BOARDS_DIR + "/demo_board/Options.cmake"
        repo = Repo(ROOT, {options: 'set(OPENBSW_PLATFORM "stm32" CACHE STRING "" FORCE)\n'})
        ctx = resolve_context(repo, None, "demo_board", [])
        self.assertEqual(ctx, Context("stm32", "demo_board", ("stm32f4", "stm32g4")))
        mcu_ci = {r.step.id: r for r in run(repo, ctx)}["mcu-2-ci"]
        self.assertEqual(mcu_ci.result, Result.PASS)

    def test_explicit_soc_wins(self):
        self.assertEqual(resolve_context(R, "stm32", None, ["x"]).socs, ("x",))


class TestSeededDefects(unittest.TestCase):
    def test_seeded_defects(self):
        baseline = {step_id: r.result for step_id, r in results(R).items()}
        for overlay, step_id, expected, needle, also in DEFECTS:
            with self.subTest(step=step_id, needle=needle):
                res = results(Repo(ROOT, overlay))
                self.assertEqual(res[step_id].result, expected)
                text = " ".join(f"{f.path} {f.message}" for f in res[step_id].findings)
                self.assertIn(needle, text)
                changed = {i for i, r in res.items() if r.result != baseline[i]}
                self.assertEqual(changed - set(also), {step_id})

    def test_next_step_skips_manual_while_work_is_left(self):
        repo = Repo(ROOT, set_gate(OPTIONS, "PLATFORM_SUPPORT_CAN", "OFF"))
        table = render_table(run(repo, resolve_context(repo, None, "nucleo_g474re", [])))
        self.assertIn("Next: board-5-features", table)

    def test_next_step_is_manual_when_nothing_else_is_left(self):
        table = render_table(run(R, resolve_context(R, None, "nucleo_g474re", [])))
        self.assertIn("Next: board-4-bringup", table)

    def test_single_soc_missing_bazel_platform(self):
        res = run(R, resolve_context(R, "stm32", None, ["stm32h7"]))
        ci = {r.step.id: r for r in res}["mcu-2-ci"]
        self.assertEqual(ci.result, Result.FAIL)
        self.assertIn("stm32h7", " ".join(f.message for f in ci.findings))


class TestAllPorts(unittest.TestCase):
    def test_finds_the_hardware_ports_and_skips_the_host_platform(self):
        self.assertEqual(sorted(all_ports(R)), sorted(PORTS))

    def test_finds_a_new_board_and_an_mcu_port_without_board(self):
        repo = Repo(
            ROOT,
            {
                BOARDS_DIR + "/demo_board/Options.cmake": 'set(OPENBSW_PLATFORM "stm32")\n',
                "platforms/demo_mcu/CMakeLists.txt": "",
            },
        )
        ports = all_ports(repo)
        self.assertIn(("stm32", "demo_board"), ports)
        self.assertIn(("demo_mcu", None), ports)

    def test_board_without_mcu_is_kept_for_the_error_report(self):
        repo = Repo(ROOT, {BOARDS_DIR + "/demo_board/Options.cmake": ""})
        self.assertIn((None, "demo_board"), all_ports(repo))


class TestCheckAll(unittest.TestCase):
    def call(self, repo):
        out, err = io.StringIO(), io.StringIO()
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
            code = check_all(repo, False)
        return code, out.getvalue(), err.getvalue()

    def test_one_failing_port_fails_the_run_and_is_named(self):
        code, out, _ = self.call(Repo(ROOT, set_gate(OPTIONS, "PLATFORM_SUPPORT_CAN", "OFF")))
        self.assertEqual(code, 1)
        self.assertIn(f"Ports: {len(PORTS)} checked, 1 with FAIL: nucleo_g474re", out)

    def test_stub_markers_do_not_fail_the_run(self):
        repo = Repo(ROOT, {TIMER_SRC: R.text(TIMER_SRC) + "// " + MARKER + ": implement\n"})
        code, out, _ = self.call(repo)
        self.assertEqual(code, 0)
        self.assertRegex(out, r"mcu-4-mandatory\s+TODO")

    def test_board_without_mcu_fails_the_run_and_the_others_are_still_checked(self):
        code, out, err = self.call(Repo(ROOT, {BOARDS_DIR + "/demo_board/Options.cmake": ""}))
        self.assertEqual(code, 1)
        self.assertIn("demo_board/Options.cmake", err)
        self.assertIn(f"Ports: {len(PORTS)} checked, 0 with FAIL", out)


class TestKnownFindings(unittest.TestCase):
    CTX = Context("stm32", "nucleo_g474re", ("stm32g4",))

    def applied(self, repo, known):
        return {r.step.id: r for r in apply_known(run(repo, self.CTX), self.CTX, known)}

    def test_recorded_finding_becomes_known(self):
        repo = Repo(ROOT, set_gate(OPTIONS, "PLATFORM_SUPPORT_CAN", "OFF"))
        known = {"nucleo_g474re": {"board-5-features": ["PLATFORM_SUPPORT_CAN"]}}
        step = self.applied(repo, known)["board-5-features"]
        self.assertEqual(step.result, Result.KNOWN)
        self.assertEqual([f.result for f in step.findings], [Result.KNOWN])

    def test_other_findings_of_the_step_still_fail(self):
        repo = Repo(ROOT, set_gate(OPTIONS, "PLATFORM_SUPPORT_CAN", "OFF"))
        known = {"nucleo_g474re": {"board-5-features": ["PLATFORM_SUPPORT_IO"]}}
        step = self.applied(repo, known)["board-5-features"]
        self.assertEqual(step.result, Result.FAIL)
        self.assertIn("PLATFORM_SUPPORT_CAN", step.findings[0].message)

    def test_record_without_finding_fails(self):
        known = {"nucleo_g474re": {"board-5-features": ["PLATFORM_SUPPORT_CAN"]}}
        step = self.applied(R, known)["board-5-features"]
        self.assertEqual(step.result, Result.FAIL)
        self.assertIn("is gone", step.findings[0].message)

    def test_records_of_other_ports_do_not_apply(self):
        repo = Repo(ROOT, set_gate(OPTIONS, "PLATFORM_SUPPORT_CAN", "OFF"))
        known = {"nucleo_f413zh": {"board-5-features": ["PLATFORM_SUPPORT_CAN"]}}
        self.assertEqual(self.applied(repo, known)["board-5-features"].result, Result.FAIL)

    def test_todo_is_never_known(self):
        repo = Repo(ROOT, {TIMER_SRC: R.text(TIMER_SRC) + "// " + MARKER + ": implement\n"})
        known = {"nucleo_g474re": {"mcu-4-mandatory": ["stub marker"]}}
        step = self.applied(repo, known)["mcu-4-mandatory"]
        self.assertEqual(step.result, Result.FAIL)
        self.assertEqual({f.result for f in step.findings}, {Result.TODO, Result.FAIL})

    def test_records_name_existing_ports_and_steps(self):
        boards = {board for _, board in all_ports(R)}
        steps = {s.id for s in STEPS}
        for port, records in KNOWN_FINDINGS.items():
            self.assertIn(port, boards)
            self.assertLessEqual(set(records), steps)


class TestCli(unittest.TestCase):
    def call(self, argv):
        out, err = io.StringIO(), io.StringIO()
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
            code = main(argv)
        return code, out.getvalue()

    def test_unknown_port(self):
        code, out = self.call(["--mcu", "nope", "--board", "nope", "--root", str(ROOT)])
        self.assertEqual(code, 1)
        self.assertIn("platforms/nope", out)
        self.assertIn("not found", out)

    def test_usage(self):
        self.assertEqual(self.call([])[0], 2)
        for extra in (["--board", "x"], ["--mcu", "x"], ["--soc", "x"], ["--build"]):
            self.assertEqual(self.call(["--all", "--root", str(ROOT)] + extra)[0], 2)

    def test_all_ports_of_the_repository(self):
        code, out = self.call(["--all", "--root", str(ROOT)])
        self.assertEqual(code, 0, out)
        for _, board in PORTS:
            self.assertIn(f"board={board} ", out)
        self.assertNotIn("board=posix", out)
        self.assertIn(f"Ports: {len(PORTS)} checked, 0 with FAIL", out)

    def test_all_as_json(self):
        code, out = self.call(["--all", "--root", str(ROOT), "--json"])
        self.assertEqual(code, 0)
        data = json.loads(out)
        self.assertEqual(sorted(d["board"] for d in data), sorted(b for _, b in PORTS))
        self.assertEqual(set(data[0]), {"mcu", "board", "soc", "steps"})
        self.assertEqual(len(data[0]["steps"]), len(STEPS))

    def test_known_finding_does_not_fail_the_port(self):
        code, out = self.call(["--board", "s32k148evb", "--root", str(ROOT)])
        self.assertEqual(code, 0)
        self.assertRegex(out, r"board-5-features\s+KNOWN")

    def test_existing_board_exit_code_and_table(self):
        code, out = self.call(["--board", "nucleo_g474re", "--root", str(ROOT)])
        self.assertEqual(code, 0)
        self.assertRegex(out, r"board-4-bringup\s+MANUAL")
        self.assertRegex(out, r"mcu-1-skeleton\s+PASS")

    def test_root_found_from_any_cwd(self):
        cwd = os.getcwd()
        try:
            os.chdir(ROOT / "platforms/stm32")
            code, _ = self.call(["--board", "nucleo_g474re"])
        finally:
            os.chdir(cwd)
        self.assertEqual(code, 0)

    def test_json_roundtrip(self):
        code, out = self.call(["--board", "nucleo_g474re", "--root", str(ROOT), "--json"])
        self.assertEqual(code, 0)
        data = json.loads(out)
        self.assertEqual(len(data), len(STEPS))
        self.assertEqual(set(data[0]), {"id", "title", "result", "guide", "findings"})
        bringup = next(d for d in data if d["id"] == "board-4-bringup")
        self.assertEqual(bringup["result"], "MANUAL")
        self.assertEqual(set(bringup["findings"][0]), {"result", "message", "path"})

    def test_render_functions_agree(self):
        res = run(R, resolve_context(R, None, "nucleo_g474re", []))
        self.assertEqual(len(json.loads(render_json(res))), len(res))
        self.assertIn("Next:", render_table(res))


if __name__ == "__main__":
    unittest.main()
