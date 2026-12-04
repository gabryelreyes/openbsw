# *******************************************************************************
# Copyright (c) 2026 Accenture
#
# This program and the accompanying materials are made available under the
# terms of the Apache License Version 2.0 which is available at
# https://www.apache.org/licenses/LICENSE-2.0
#
# SPDX-License-Identifier: Apache-2.0
# *******************************************************************************

"""Build verification of a port, run for real.

CMake presets are built through .ci/build.py, the runner CI uses: it selects the compiler of
the development container and proves the port's BuildOpTpl entries at the same time. Bazel
configs are built as in .github/workflows/bazel.yml.

The commands run directly if cmake is installed (inside the development container) and
through `docker compose run development` otherwise, which is the supported tooling.
"""

import os
import re
import shutil
import subprocess
import sys

from repo import Repo
from steps import BUILD_PY, Context, Finding, Result

DOCKER_PREFIX = ["docker", "compose", "run", "--rm", "-T", "development"]
BAZEL_NO_TESTS = 4  # exit code of `bazel test` when the pattern holds no test, as in bazel.yml
TAIL_LINES = 15
CXX_ID = "gcc"
CXX_STANDARD = "17"
FIRMWARE_CONFIG = "RelWithDebInfo"  # the config of the arm presets in build.yml
GCC_CANDIDATES = ("/opt/arm-gnu-toolchain/bin/arm-none-eabi-gcc", "arm-none-eabi-gcc")


def _ci(preset, platform, config) -> list:
    return ["python3", BUILD_PY, "--preset", preset, "--platform", platform,
            "--cxxid", CXX_ID, "--cxxstd", CXX_STANDARD, "--config", config]


def _preset_builds(repo: Repo, ctx: Context) -> list:
    """(preset, command) for the unit-test presets and the board presets."""
    builds = []
    for preset in repo.unit_test_presets(ctx.mcu):
        config = repo.cache_variables(preset).get("CMAKE_DEFAULT_BUILD_TYPE", "Debug")
        builds.append((preset, _ci(preset, "linux", config)))
    board_presets = repo.board_presets(ctx.board) if ctx.board else {}
    for preset in board_presets.values():
        builds.append((preset, _ci(preset, "arm", FIRMWARE_CONFIG)))
    return builds


def _bazel_builds(repo: Repo, ctx: Context) -> list:
    configs = repo.bazelrc_configs()

    def configs_of(platform_name):
        return [c for c, p in configs.items() if p == platform_name]

    commands = []
    for soc in ctx.socs:
        for config in configs_of(soc + "_unit_test"):
            commands.append(["bazel", "test", f"--config={config}", "//..."])
    platforms = repo.firmware_platforms(ctx.board) if ctx.board else []
    for platform in platforms:
        for config in configs_of(platform.name):
            commands.append(["bazel", "build", f"--config={config}", "//..."])
    return commands


def build_commands(repo: Repo, ctx: Context) -> list:
    return [command for _, command in _preset_builds(repo, ctx)] + _bazel_builds(repo, ctx)


def runner_prefix(which=shutil.which):
    """[] to run directly, the docker prefix to run in the container, None if neither works."""
    if which("cmake"):
        return []
    if which("docker"):
        return list(DOCKER_PREFIX)
    return None


def _environment(root) -> dict:
    env = dict(os.environ)
    # docker-compose.yaml mounts ${PWD}; a subprocess keeps the caller's PWD even with cwd set
    env["PWD"] = str(root)
    env.setdefault("DOCKER_UID", str(os.getuid()))
    env.setdefault("DOCKER_GID", str(os.getgid()))
    env.setdefault("DOCKER_HISTORY", "/dev/null")
    return env


def _execute(execute, prefix, command, root):
    return execute(
        prefix + command,
        cwd=root,
        env=_environment(root),
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        text=True,
    )


def toolchain_info(repo: Repo, execute=subprocess.run, which=shutil.which) -> str:
    """One line naming the compiler and where the builds run, for the report."""
    prefix = runner_prefix(which)
    if prefix is None:
        return "no toolchain"
    where = "development container" if prefix else "host"
    for compiler in GCC_CANDIDATES:
        try:
            done = _execute(execute, prefix, [compiler, "--version"], repo.root)
        except OSError:
            continue
        # docker compose writes its own progress lines before the output of the command
        lines = [line.strip() for line in (done.stdout or "").splitlines() if "gcc" in line]
        if done.returncode == 0 and lines:
            return f"{lines[0]} ({where})"
    return f"arm-none-eabi-gcc not found ({where})"


def _run(execute, prefix, command, root, preset="") -> Finding:
    text = " ".join(command)
    print(f"[build] {text}", file=sys.stderr, flush=True)
    try:
        done = _execute(execute, prefix, command, root)
        code, output = done.returncode, done.stdout or ""
    except OSError as error:
        code, output = 1, str(error)
    no_tests = command[:2] == ["bazel", "test"] and code == BAZEL_NO_TESTS
    if code == 0 and preset and f'Running build operation "{preset}"' not in output:
        # .ci/build.py exits with 0 when no entry matches the platform, compiler or config
        return Finding(
            Result.FAIL,
            f"{text}: built nothing, the BuildOpTpl of {preset} does not match these arguments",
            BUILD_PY,
        )
    if code == 0 or no_tests:
        return Finding(Result.PASS, text)
    tail = "\n".join(output.strip().splitlines()[-TAIL_LINES:])
    return Finding(Result.FAIL, f"{text}: exit code {code}\n{tail}")


def run_builds(repo: Repo, ctx: Context, execute=subprocess.run, which=shutil.which) -> list:
    prefix = runner_prefix(which)
    if prefix is None:
        return [
            Finding(
                Result.FAIL,
                "no cmake and no docker on PATH: run inside the development container "
                "or install docker",
            )
        ]
    findings = []
    ci_runner = "\n".join(repo.lines(BUILD_PY))
    for preset, command in _preset_builds(repo, ctx):
        # .ci/build.py builds nothing for a preset it does not know, and still exits with 0.
        if not re.search(rf'"{re.escape(preset)}"\s*:\s*BuildOpTpl\(', ci_runner):
            findings.append(
                Finding(Result.FAIL, f"preset {preset} has no BuildOpTpl, not built", BUILD_PY)
            )
            continue
        findings.append(_run(execute, prefix, command, repo.root, preset))
    for command in _bazel_builds(repo, ctx):
        findings.append(_run(execute, prefix, command, repo.root))
    return findings
