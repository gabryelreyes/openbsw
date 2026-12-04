# *******************************************************************************
# Copyright (c) 2026 Accenture
#
# This program and the accompanying materials are made available under the
# terms of the Apache License Version 2.0 which is available at
# https://www.apache.org/licenses/LICENSE-2.0
#
# SPDX-License-Identifier: Apache-2.0
# *******************************************************************************

"""The porting steps and what proves each of them.

One Step per step of doc/dev/platforms/porting/{mcu,board}.rst. The guide is the source of
truth: if a check and the guide disagree, fix the guide or the check, never add an exception
for one port.

Interfaces are located by what they define, not by folder name, because the guide allows some
of them in either the MCU port or the board port (startup code, SystemTimer.cpp).
"""

import enum
import re
from dataclasses import dataclass
from typing import Callable

from repo import BAZEL_PLATFORMS, BOARDS_DIR, MCUS_DIR, RTOSES, Repo

ROOT_CMAKE = "CMakeLists.txt"
BUILD_PY = ".ci/build.py"
BUILD_YML = ".github/workflows/build.yml"
BAZEL_YML = ".github/workflows/bazel.yml"
BAZELRC = ".bazelrc"
SOC_CONSTRAINTS = "bazel/platform/constraints/soc/BUILD.bazel"
BAZEL_FEATURES = "bazel/config/features/BUILD.bazel"
DOC_INDEX = "doc/dev/index.rst"

SOURCES = (".cpp", ".cc", ".c", ".S", ".s")
HEADERS = (".h", ".hpp")

# Feature switches of the guide's interface table. Every board defines all of them.
HARDWARE_GATES = ("CAN", "ETHERNET", "STORAGE", "IO", "WATCHDOG", "MPU", "ROM_CHECK")

# Modules every MCU port needs. Stub markers anywhere else count for the optional drivers.
MANDATORY_MODULES = (
    "bspMcu",
    "bspClock",
    "bspTimer",
    "bspInterruptsImpl",
    "bspUart",
    "etlImpl",
    "3rdparty",
    "unitTest",
)

# Board files that exist on every board: patterns relative to the board folder.
BOARD_ALWAYS = (
    "Options.cmake",
    "CMakeLists.txt",
    "main/CMakeLists.txt",
    "main/BUILD.bazel",
    "main/src/main.cpp",
    "main/include/lifecycle/StaticBsp.h",
    "main/src/lifecycle/StaticBsp.cpp",
    "main/src/os/isr/isr_*.cpp",
    "main/src/osHooks/freertos/osHooks.cpp",
    "main/src/osHooks/threadx/osHooks.cpp",
    "main/linkerscript/*",
    "bspConfiguration/CMakeLists.txt",
    "bspConfiguration/BUILD.bazel",
    "bspConfiguration/include/bsp/uart/UartConfig.h",
    "bspConfiguration/src/bsp/uart/UartConfig.cpp",
    "bspConfiguration/src/bsp/stdIo/stdIo.cpp",
    "freeRtosCoreConfiguration/include/os/FreeRtosPlatformConfig.h",
    "threadXCoreConfiguration/include/tx_user.h",
    "safety/safeLifecycle/**/SafetyManager.*",
)

# Board files needed once a feature switch is ON: patterns relative to the board folder.
BOARD_PER_GATE = {
    "CAN": ("main/**/CanSystem.h", "main/**/CanSystem.cpp"),
    "ETHERNET": ("main/**/*EthernetSystem*", "ethConfiguration/include/ethConfig.h"),
    "STORAGE": ("bspConfiguration/**/eeprom/*",),
    "IO": ("bspConfiguration/include/bsp/io/**/*", "safety/safeIo/*"),
    "WATCHDOG": ("main/src/os/isr/isr_wdg.cpp",),
    "MPU": ("safety/safeMemory/*",),
    "ROM_CHECK": ("safety/safeMemory/*",),
}


class Result(enum.IntEnum):
    """Ordered so that the worst finding decides the result of a step."""

    PASS = 0
    MANUAL = 1
    KNOWN = 2  # a FAIL that is recorded in known.py
    TODO = 3
    FAIL = 4


@dataclass(frozen=True)
class Context:
    mcu: str
    board: str = None
    socs: tuple = ()


@dataclass(frozen=True)
class Finding:
    result: Result
    message: str
    path: str = ""


@dataclass(frozen=True)
class Step:
    id: str
    title: str
    guide: str
    check: Callable


def fail(message, path=""):
    return Finding(Result.FAIL, message, path)


# --- locating things --------------------------------------------------------------------


def mcu_dir(ctx):
    return f"{MCUS_DIR}/{ctx.mcu}"


def board_dir(board):
    return f"{BOARDS_DIR}/{board}"


def boards_of(repo: Repo, mcu: str) -> list:
    """Board folders whose Options.cmake selects this MCU port."""
    boards = []
    for options in repo.glob(f"{BOARDS_DIR}/*/Options.cmake"):
        board = options.split("/")[-2]
        if repo.options(board).get("OPENBSW_PLATFORM") == mcu:
            boards.append(board)
    return boards


def boards(repo, ctx) -> list:
    return [ctx.board] if ctx.board else boards_of(repo, ctx.mcu)


def gates_on(repo, ctx) -> set:
    on = set()
    for board in boards(repo, ctx):
        options = repo.options(board)
        on |= {g for g in HARDWARE_GATES if options.get("PLATFORM_SUPPORT_" + g) == "ON"}
    return on


def grep(repo, directories, pattern, suffixes) -> str:
    """First file below the directories that matches; tests and RTOS sources are skipped."""
    regex = re.compile(pattern)
    for directory in directories:
        for rel in repo.glob(directory + "/**/*"):
            if not rel.endswith(suffixes) or "/test/" in rel or "/3rdparty/" in rel:
                continue
            if regex.search(repo.text(rel)):
                return rel
    return ""


def has_line(repo, rel, pattern) -> bool:
    regex = re.compile(pattern)
    return any(regex.search(line) for line in repo.lines(rel))


def marker_findings(repo, directory, keep) -> list:
    """One TODO finding per file that still carries stub markers and passes keep()."""
    per_file = {}
    for hit in repo.stub_markers(directory):
        rel = hit.rsplit(":", 1)[0]
        if keep(rel):
            per_file.setdefault(rel, []).append(hit)
    return [
        Finding(Result.TODO, f"{len(hits)} stub marker(s) left, first at {hits[0]}", rel)
        for rel, hits in per_file.items()
    ]


def is_mandatory_module(ctx, rel) -> bool:
    parts = rel[len(mcu_dir(ctx)) + 1 :].split("/")
    return any(part in MANDATORY_MODULES for part in parts[:2]) or len(parts) == 1


def ci_preset_findings(repo, preset, platform) -> list:
    """The preset must be wired into CI for the given platform (linux or arm). An entry for
    another platform does not count: .ci/build.py then builds nothing and still exits with 0."""
    findings = []
    quoted = re.escape(f'"{preset}"')
    block = re.search(
        rf"{quoted}\s*:\s*BuildOpTpl\((.*?)^\s*\),?\s*$",
        "\n".join(repo.lines(BUILD_PY)),
        re.S | re.M,
    )
    if not block:
        findings.append(fail(f"no BuildOpTpl for preset {preset}", BUILD_PY))
    elif not re.search(rf'platforms\s*=\s*\[[^\]]*"{platform}"', block.group(1)):
        findings.append(fail(f'BuildOpTpl of {preset} must list the platform "{platform}"', BUILD_PY))
    if not has_line(repo, BUILD_YML, rf"^\s*preset:\s*\[.*{quoted}"):
        findings.append(fail(f"preset {preset} is not in matrix.preset", BUILD_YML))
    lines = repo.lines(BUILD_YML)
    platforms = [
        match.group(1)
        for i, line in enumerate(lines[:-1])
        if re.match(rf"\s*-\s*preset:\s*{quoted}\s*$", line)
        for match in [re.match(r"\s*platform:\s*\"?(\w+)\"?\s*$", lines[i + 1])]
        if match
    ]
    if not platforms:
        findings.append(fail(f"no matrix include entry with a platform for {preset}", BUILD_YML))
    elif platform not in platforms:
        findings.append(
            fail(f'the matrix include entry of {preset} must have platform: "{platform}"', BUILD_YML)
        )
    return findings


def bazel_config_findings(repo, platform_name) -> list:
    """The platform needs a .bazelrc config and a bazel.yml step that uses it."""
    configs = [c for c, p in repo.bazelrc_configs().items() if p == platform_name]
    if not configs:
        return [fail(f"no build:<config> line for platform {platform_name}", BAZELRC)]
    used = any(has_line(repo, BAZEL_YML, rf"--config={re.escape(c)}(?!\w)") for c in configs)
    if not used:
        return [fail(f"no step with --config={configs[0]}", BAZEL_YML)]
    return []


def base_platforms(repo, board) -> list:
    """Firmware platforms whose own flags point into the board folder."""
    needle = f"//{board_dir(board)}"
    return [
        p
        for p in repo.firmware_platforms(board)
        if any(re.search(re.escape(needle) + r"[/:]", flag) for flag in p.flags)
    ]


# --- MCU port -----------------------------------------------------------------------------


def mcu_1_skeleton(repo, ctx):
    findings = []
    directory = mcu_dir(ctx)
    for rel in ("CMakeLists.txt", "bsp/CMakeLists.txt", "unitTest/CMakeLists.txt"):
        if not repo.exists(f"{directory}/{rel}"):
            findings.append(fail("missing", f"{directory}/{rel}"))
    if not has_line(repo, ROOT_CMAKE, rf'OPENBSW_PLATFORM\s+STREQUAL\s+"{re.escape(ctx.mcu)}"'):
        findings.append(fail(f'no unit-test branch for OPENBSW_PLATFORM "{ctx.mcu}"', ROOT_CMAKE))
    if not has_line(repo, ROOT_CMAKE, rf"add_subdirectory\(\s*{re.escape(directory)}/unitTest"):
        findings.append(fail(f"{directory}/unitTest is not added", ROOT_CMAKE))
    presets = repo.unit_test_presets(ctx.mcu)
    for build_type in ("Debug", "Release"):
        if not any(
            repo.cache_variables(p).get("CMAKE_DEFAULT_BUILD_TYPE") == build_type for p in presets
        ):
            findings.append(
                fail(
                    f"no unit-test configure preset for {build_type} "
                    f"(tests-{ctx.mcu}-{build_type.lower()})",
                    "CMakePresets.json",
                )
            )
    for preset in presets:
        for kind in ("build", "test"):
            if preset not in repo.preset_names(kind):
                findings.append(fail(f"no {kind} preset named {preset}", "CMakePresets.json"))
    return findings


def mcu_2_ci(repo, ctx):
    findings = []
    for preset in repo.unit_test_presets(ctx.mcu):
        findings += ci_preset_findings(repo, preset, "linux")
    if not ctx.socs:
        findings.append(fail("no SoC constraint known for this MCU; pass --soc", SOC_CONSTRAINTS))
    platforms = repo.bazel_platforms()
    for soc in ctx.socs:
        for name in (soc, "is_" + soc):
            if not has_line(repo, SOC_CONSTRAINTS, rf'name\s*=\s*"{re.escape(name)}"'):
                findings.append(fail(f'no target named "{name}"', SOC_CONSTRAINTS))
        platform = platforms.get(soc + "_unit_test")
        if platform is None:
            findings.append(fail(f"no platform {soc}_unit_test", BAZEL_PLATFORMS))
            continue
        if not any(c.endswith(f"constraints/soc:{soc}") for c in platform.constraint_values):
            findings.append(
                fail(f"platform {platform.name} lacks the {soc} constraint", BAZEL_PLATFORMS)
            )
        findings += bazel_config_findings(repo, platform.name)
    return findings


def mcu_3_vendor(repo, ctx):
    findings = []
    directory = mcu_dir(ctx)
    if not repo.glob(f"{directory}/bsp/bspMcu/**/mcu/mcu.h"):
        findings.append(fail("no mcu/mcu.h in bspMcu", f"{directory}/bsp/bspMcu"))
    candidates = repo.glob(f"{directory}/**/*.S") + repo.glob(f"{directory}/**/*.s")
    for board in boards(repo, ctx):
        candidates += repo.glob(f"{board_dir(board)}/main/src/bsp/*.S")
    if not any("startup" in rel.rsplit("/", 1)[-1].lower() for rel in candidates):
        findings.append(
            fail("no startup code (startup*.S) in the MCU port or in <board>/main/src/bsp", directory)
        )
    return findings


def mcu_4_mandatory(repo, ctx):
    findings = []
    directory = mcu_dir(ctx)
    everywhere = [directory] + [board_dir(b) for b in boards(repo, ctx)]
    if not grep(repo, everywhere, r"\bvoid\s+initSystemTimer\s*\(", SOURCES):
        findings.append(
            fail("no definition of initSystemTimer() (bsp/timer/SystemTimer.h)", directory)
        )
    if not grep(repo, [directory], r"\bvoid\s+softwareSystemReset\s*\(", SOURCES):
        findings.append(
            fail("no definition of softwareSystemReset() (reset/softwareSystemReset.h)", directory)
        )
    for header in ("interrupts/suspendResumeAllInterrupts.h", "include/bsp/Uart.h"):
        if not repo.glob(f"{directory}/**/{header}"):
            findings.append(fail(f"no {header}", directory))
    if not repo.exists(f"{directory}/etlImpl"):
        findings.append(fail("missing", f"{directory}/etlImpl"))
    for rtos, pattern, alias in (
        ("FreeRTOS", "freertos*", "freeRtosPort"),
        ("ThreadX", "threadx*", "threadXPort"),
    ):
        ported = repo.glob(f"{directory}/3rdparty/{pattern}")
        aliased = any(
            has_line(repo, f"{board_dir(b)}/CMakeLists.txt", rf"add_library\(\s*{alias}\s+ALIAS")
            for b in boards(repo, ctx)
        )
        if not ported and not aliased:
            findings.append(fail(f"no {rtos} port ({pattern}) and no board aliases {alias}",
                                 f"{directory}/3rdparty"))
    modules = {
        rel.rsplit("/", 1)[0]
        for name in ("CMakeLists.txt", "BUILD.bazel", "module.spec")
        for rel in repo.glob(f"{directory}/bsp/*/{name}")
    }
    for module in sorted(modules):
        for name in ("CMakeLists.txt", "BUILD.bazel", "module.spec"):
            if not repo.exists(f"{module}/{name}"):
                findings.append(fail("missing", f"{module}/{name}"))
    findings += marker_findings(repo, directory, lambda rel: is_mandatory_module(ctx, rel))
    return findings


def mcu_6_optional(repo, ctx):
    findings = []
    directory = mcu_dir(ctx)
    on = gates_on(repo, ctx)

    def need(gate, found, what):
        if gate in on and not found:
            findings.append(fail(f"PLATFORM_SUPPORT_{gate} is ON: no {what}", directory))

    need("CAN", grep(repo, [directory], r"\bAbstractCANTransceiver\b", HEADERS),
         "can::AbstractCANTransceiver implementation")
    need("ETHERNET", repo.exists(f"{directory}/lwipSysArch"), "lwipSysArch")
    need("STORAGE", grep(repo, [directory], r"\bIEepromDriver\b", HEADERS),
         "eeprom::IEepromDriver implementation")
    need("IO", repo.exists(f"{directory}/bsp/bspIo"), "bsp/bspIo")
    need("WATCHDOG", repo.exists(f"{directory}/safety/safeBspMcuWatchdog"),
         "safety/safeBspMcuWatchdog")
    findings += marker_findings(repo, directory, lambda rel: not is_mandatory_module(ctx, rel))
    return findings


def mcu_doc(repo, ctx):
    findings = []
    page = f"doc/dev/modules/{ctx.mcu}.rst"
    if not repo.exists(page):
        findings.append(fail("missing", page))
    if not has_line(repo, DOC_INDEX, rf"^\s*modules/{re.escape(ctx.mcu)}\s*$"):
        findings.append(fail(f"modules/{ctx.mcu} is not in a toctree", DOC_INDEX))
    return findings


# --- board port ---------------------------------------------------------------------------


def board_1_skeleton(repo, ctx):
    findings = []
    directory = board_dir(ctx.board)
    for pattern in BOARD_ALWAYS:
        if not repo.glob(f"{directory}/{pattern}"):
            findings.append(fail("missing", f"{directory}/{pattern}"))
    options = repo.options(ctx.board)
    options_file = f"{directory}/Options.cmake"
    if options.get("OPENBSW_PLATFORM") != ctx.mcu:
        findings.append(fail(f'OPENBSW_PLATFORM is not "{ctx.mcu}"', options_file))
    for gate in HARDWARE_GATES:
        if "PLATFORM_SUPPORT_" + gate not in options:
            findings.append(fail(f"PLATFORM_SUPPORT_{gate} is not defined", options_file))
    return findings


def board_2_presets(repo, ctx):
    findings = []
    presets = repo.board_presets(ctx.board)
    for rtos in RTOSES:
        if rtos not in presets:
            findings.append(
                fail(
                    f"no configure preset with BUILD_TARGET_PLATFORM={ctx.board.upper()} "
                    f"and BUILD_TARGET_RTOS={rtos}",
                    "CMakePresets.json",
                )
            )
    for preset in presets.values():
        if preset not in repo.preset_names("build"):
            findings.append(fail(f"no build preset named {preset}", "CMakePresets.json"))
        resolved = repo.configure_preset(preset)
        for key in ("binaryDir", "toolchainFile"):
            if not resolved.get(key):
                findings.append(fail(f"preset {preset} has no {key}", "CMakePresets.json"))
    return findings


def board_3_ci(repo, ctx):
    findings = []
    for preset in repo.board_presets(ctx.board).values():
        findings += ci_preset_findings(repo, preset, "arm")
    platforms = repo.firmware_platforms(ctx.board)
    if not platforms:
        return findings + [
            fail(f"no platform with flags pointing into {board_dir(ctx.board)}", BAZEL_PLATFORMS)
        ]
    if not any("--//bazel/config/rtos=threadx" in p.flags for p in platforms):
        findings.append(
            fail(f"no ThreadX variant with parents = [\":{platforms[0].name}\"]", BAZEL_PLATFORMS)
        )
    for platform in platforms:
        findings += bazel_config_findings(repo, platform.name)
    return findings


def board_4_bringup(repo, ctx):
    findings = marker_findings(repo, board_dir(ctx.board), lambda rel: True)
    findings.append(
        Finding(
            Result.MANUAL,
            "cannot be checked: confirm that the console prints on the terminal UART",
            board_dir(ctx.board),
        )
    )
    return findings


def board_5_features(repo, ctx):
    findings = []
    directory = board_dir(ctx.board)
    options = repo.options(ctx.board)
    known = set(re.findall(r'bool_flag\(\s*name\s*=\s*"(\w+)"', repo.text(BAZEL_FEATURES)))
    for platform in base_platforms(repo, ctx.board):
        features = dict(
            match.groups()
            for flag in platform.flags
            for match in [re.match(r"--//bazel/config/features:(\w+)=(true|false)$", flag)]
            if match
        )
        for name, value in options.items():
            feature = name[len("PLATFORM_SUPPORT_") :].lower()
            if not name.startswith("PLATFORM_SUPPORT_") or feature not in known:
                continue
            # a feature flag the platform does not set keeps its default, which is false
            in_bazel = features.get(feature, "false")
            if (value == "ON") != (in_bazel == "true"):
                how = "" if feature in features else " (not set, default)"
                findings.append(
                    fail(
                        f"{name} is {value} in Options.cmake but features:{feature}="
                        f"{in_bazel}{how} in platform {platform.name}",
                        BAZEL_PLATFORMS,
                    )
                )
    for gate, patterns in BOARD_PER_GATE.items():
        if options.get("PLATFORM_SUPPORT_" + gate) != "ON":
            continue
        for pattern in patterns:
            if not repo.glob(f"{directory}/{pattern}"):
                findings.append(
                    fail(f"PLATFORM_SUPPORT_{gate} is ON: missing", f"{directory}/{pattern}")
                )
    owned = (mcu_dir(ctx) + "/", directory + "/")
    for platform in repo.firmware_platforms(ctx.board):
        for flag in platform.flags:
            match = re.search(r"=//([^:=]+):[^=]+$", flag)
            if match and (match.group(1) + "/").startswith(owned):
                if not repo.exists(match.group(1) + "/BUILD.bazel"):
                    findings.append(
                        fail(f"flag of platform {platform.name} points to a package without "
                             f"BUILD.bazel: {flag}", match.group(1))
                    )
    return findings


def board_6_doc(repo, ctx):
    own_page = f"doc/dev/platforms/{ctx.board}/index.rst"
    if repo.exists(own_page):
        if has_line(repo, DOC_INDEX, rf"^\s*platforms/{re.escape(ctx.board)}/index\s*$"):
            return []
        return [fail(f"platforms/{ctx.board}/index is not in a toctree", DOC_INDEX)]
    name = re.compile(re.escape(ctx.board).replace("_", "[-_ ]"), re.I)
    for page in repo.glob("doc/dev/platforms/*/*.rst"):
        folder = page.split("/")[3]
        if folder == "porting" or not name.search(repo.text(page)):
            continue
        if has_line(repo, DOC_INDEX, rf"^\s*platforms/{re.escape(folder)}/index\s*$"):
            return []
    return [fail("no board page and no MCU family page that names the board", own_page)]


STEPS = [
    Step("mcu-1-skeleton", "Build system skeleton", "mcu.rst Steps 1 (Skeleton)", mcu_1_skeleton),
    Step("mcu-2-ci", "Unit-test CI and Bazel unit-test platform", "mcu.rst Steps 2 (CI)", mcu_2_ci),
    Step("mcu-3-vendor", "Vendor headers and startup code",
         "mcu.rst Steps 3 (Vendor code and toolchain)", mcu_3_vendor),
    Step("mcu-4-mandatory", "Mandatory drivers", "mcu.rst Steps 4 (Mandatory drivers)",
         mcu_4_mandatory),
    Step("mcu-6-optional", "Optional drivers of the enabled features",
         "mcu.rst Steps 6 (Optional drivers)", mcu_6_optional),
    Step("mcu-doc", "Module documentation page", "mcu.rst File Tree (doc/dev)", mcu_doc),
    Step("board-1-skeleton", "Board skeleton", "board.rst Steps 1 (Skeleton)", board_1_skeleton),
    Step("board-2-presets", "Board presets", "board.rst Steps 2 (Presets)", board_2_presets),
    Step("board-3-ci", "Firmware CI and Bazel firmware platform", "board.rst Steps 3 (CI)",
         board_3_ci),
    Step("board-4-bringup", "Bring-up on hardware", "board.rst Steps 4 (Bring-up)",
         board_4_bringup),
    Step("board-5-features", "Enabled features", "board.rst Steps 5 (Features)", board_5_features),
    Step("board-6-doc", "Board documentation", "board.rst Steps 6 (Documentation)", board_6_doc),
]
