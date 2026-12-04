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
import unittest
from pathlib import Path
from types import SimpleNamespace
from unittest import mock

import check
from build import DOCKER_PREFIX, build_commands, run_builds, runner_prefix, toolchain_info
from repo import Repo, find_root
from steps import Context, Finding, Result

ROOT = find_root(Path(__file__).resolve())
R = Repo(ROOT)
CTX = Context("stm32", "nucleo_g474re", ("stm32g4",))


def everything_installed(name):
    return "/usr/bin/" + name


def only_docker(name):
    return "/usr/bin/docker" if name == "docker" else None


class FakeExecute:
    """Stands in for subprocess.run: records the commands, returns scripted exit codes."""

    def __init__(self, codes=None, builds=True):
        self.codes = codes or {}
        self.builds = builds  # False: .ci/build.py finds no matching entry and builds nothing
        self.calls = []
        self.kwargs = []

    def __call__(self, command, **kwargs):
        self.calls.append(command)
        self.kwargs.append(kwargs)
        code = self.codes.get(len(self.calls), self.codes.get(" ".join(command), 0))
        preset = command[command.index("--preset") + 1] if "--preset" in command else ""
        built = f'Running build operation "{preset}"\n' if self.builds and preset else ""
        return SimpleNamespace(returncode=code, stdout=built + "line 1\nlast words of the tool\n")


class QuietTestCase(unittest.TestCase):
    """run_builds reports progress on stderr; keep the test output clean."""

    def setUp(self):
        redirect = contextlib.redirect_stderr(io.StringIO())
        redirect.__enter__()
        self.addCleanup(redirect.__exit__, None, None, None)


def ci(preset, platform, config):
    return ["python3", ".ci/build.py", "--preset", preset, "--platform", platform,
            "--cxxid", "gcc", "--cxxstd", "17", "--config", config]


class TestBuildCommands(unittest.TestCase):
    def test_commands_for_a_board(self):
        self.assertEqual(
            build_commands(R, CTX),
            [
                ci("tests-stm32-debug", "linux", "Debug"),
                ci("tests-stm32-release", "linux", "Release"),
                ci("nucleo-g474re-freertos", "arm", "RelWithDebInfo"),
                ci("nucleo-g474re-threadx", "arm", "RelWithDebInfo"),
                ["bazel", "test", "--config=stm32g4_unit_test", "//..."],
                ["bazel", "build", "--config=stm32g4", "//..."],
                ["bazel", "build", "--config=stm32g4_threadx", "//..."],
            ],
        )

    def test_mcu_only_has_no_firmware_builds(self):
        commands = build_commands(R, Context("stm32", None, ("stm32g4",)))
        self.assertEqual(len(commands), 3)
        self.assertNotIn(["bazel", "build", "--config=stm32g4", "//..."], commands)


class TestRunner(QuietTestCase):
    def test_direct_when_cmake_is_installed(self):
        self.assertEqual(runner_prefix(everything_installed), [])

    def test_container_when_only_docker_is_installed(self):
        self.assertEqual(runner_prefix(only_docker), DOCKER_PREFIX)
        self.assertEqual(DOCKER_PREFIX[:3], ["docker", "compose", "run"])
        self.assertEqual(DOCKER_PREFIX[-1], "development")

    def test_no_tools_is_a_finding_not_a_crash(self):
        self.assertIsNone(runner_prefix(lambda name: None))
        execute = FakeExecute()
        findings = run_builds(R, CTX, execute=execute, which=lambda name: None)
        self.assertEqual([f.result for f in findings], [Result.FAIL])
        self.assertIn("no cmake and no docker", findings[0].message)
        self.assertEqual(execute.calls, [])


class TestToolchainInfo(unittest.TestCase):
    def test_skips_container_start_messages(self):
        def execute(command, **kwargs):
            return SimpleNamespace(
                returncode=0,
                stdout=" Container dev-run-1 Creating \n Container dev-run-1 Created \n"
                "arm-none-eabi-gcc (Arm GNU Toolchain 14.3.Rel1) 14.3.1 20250623\nCopyright\n",
            )

        self.assertEqual(
            toolchain_info(R, execute=execute, which=only_docker),
            "arm-none-eabi-gcc (Arm GNU Toolchain 14.3.Rel1) 14.3.1 20250623 "
            "(development container)",
        )

    def test_no_compiler(self):
        def execute(command, **kwargs):
            return SimpleNamespace(returncode=127, stdout="not found\n")

        self.assertEqual(
            toolchain_info(R, execute=execute, which=everything_installed),
            "arm-none-eabi-gcc not found (host)",
        )


class TestRunBuilds(QuietTestCase):
    def test_all_green(self):
        execute = FakeExecute()
        findings = run_builds(R, CTX, execute=execute, which=everything_installed)
        self.assertEqual(len(execute.calls), 7)
        self.assertEqual({f.result for f in findings}, {Result.PASS})
        self.assertEqual(execute.kwargs[0]["cwd"], ROOT)

    def test_failure_names_the_command_and_the_other_builds_still_run(self):
        execute = FakeExecute({2: 1})
        findings = run_builds(R, CTX, execute=execute, which=everything_installed)
        failed = [f for f in findings if f.result == Result.FAIL]
        self.assertEqual(len(failed), 1)
        self.assertIn("--preset tests-stm32-release", failed[0].message)
        self.assertIn("last words of the tool", failed[0].message)
        self.assertEqual(len(execute.calls), 7)

    def test_preset_missing_in_the_ci_runner_is_not_a_silent_pass(self):
        text = R.text(".ci/build.py").replace('"nucleo-g474re-threadx": BuildOpTpl(', "x(")
        execute = FakeExecute()
        findings = run_builds(
            Repo(ROOT, {".ci/build.py": text}), CTX, execute=execute, which=everything_installed
        )
        failed = [f for f in findings if f.result == Result.FAIL]
        self.assertEqual(len(failed), 1)
        self.assertIn("nucleo-g474re-threadx", failed[0].message)
        self.assertIn("BuildOpTpl", failed[0].message)
        self.assertNotIn(ci("nucleo-g474re-threadx", "arm", "RelWithDebInfo"), execute.calls)

    def test_ci_runner_that_builds_nothing_is_not_a_silent_pass(self):
        execute = FakeExecute(builds=False)
        findings = run_builds(R, CTX, execute=execute, which=everything_installed)
        failed = [f for f in findings if f.result == Result.FAIL]
        self.assertEqual(len(failed), 4)
        self.assertIn("built nothing", failed[0].message)
        self.assertIn("tests-stm32-debug", failed[0].message)

    def test_bazel_test_without_tests_is_not_a_failure(self):
        execute = FakeExecute({"bazel test --config=stm32g4_unit_test //...": 4})
        findings = run_builds(R, CTX, execute=execute, which=everything_installed)
        self.assertEqual({f.result for f in findings}, {Result.PASS})

    def test_bazel_build_exit_4_is_a_failure(self):
        execute = FakeExecute({"bazel build --config=stm32g4 //...": 4})
        findings = run_builds(R, CTX, execute=execute, which=everything_installed)
        self.assertEqual([f.result for f in findings].count(Result.FAIL), 1)

    def test_container_prefix_and_environment(self):
        execute = FakeExecute()
        run_builds(R, CTX, execute=execute, which=only_docker)
        self.assertTrue(all(call[: len(DOCKER_PREFIX)] == DOCKER_PREFIX for call in execute.calls))
        env = execute.kwargs[0]["env"]
        self.assertTrue(env["DOCKER_UID"].isdigit())
        self.assertEqual(env["DOCKER_HISTORY"], "/dev/null")

    def test_container_mounts_the_checked_root_and_not_the_callers_directory(self):
        execute = FakeExecute()
        with mock.patch.dict("os.environ", {"PWD": "/somewhere/else"}):
            run_builds(R, CTX, execute=execute, which=only_docker)
        self.assertEqual(execute.kwargs[0]["env"]["PWD"], str(ROOT))


class TestCliBuildRow(unittest.TestCase):
    def call(self, argv):
        out = io.StringIO()
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(io.StringIO()):
            code = check.main(argv)
        return code, out.getvalue()

    def test_build_row_fails_the_run(self):
        failing = [Finding(Result.FAIL, "cmake --preset x: exit code 1")]
        with mock.patch("check.run_builds", return_value=failing), mock.patch(
            "check.toolchain_info", return_value="arm-none-eabi-gcc 1.2.3"
        ):
            code, out = self.call(["--board", "nucleo_g474re", "--root", str(ROOT), "--build"])
        self.assertEqual(code, 1)
        self.assertRegex(out, r"build\s+FAIL")
        self.assertIn("cmake --preset x", out)
        self.assertIn("arm-none-eabi-gcc 1.2.3", out)
        self.assertIn("Next: build", out)

    def test_no_build_row_without_the_flag(self):
        code, out = self.call(["--board", "nucleo_g474re", "--root", str(ROOT)])
        self.assertEqual(code, 0)
        self.assertNotRegex(out, r"(?m)^build\s")


if __name__ == "__main__":
    unittest.main()
