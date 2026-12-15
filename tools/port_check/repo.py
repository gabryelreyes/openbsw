# *******************************************************************************
# Copyright (c) 2026 Accenture
#
# This program and the accompanying materials are made available under the
# terms of the Apache License Version 2.0 which is available at
# https://www.apache.org/licenses/LICENSE-2.0
#
# SPDX-License-Identifier: Apache-2.0
# *******************************************************************************

"""Facts about the repository that the porting checks are built on.

Everything is read-only. The optional overlay replaces or deletes files in memory, so tests
can simulate a defect without touching the working tree.
"""

import json
import re
from dataclasses import dataclass
from pathlib import Path

BOARDS_DIR = "executables/referenceApp/platforms"
MCUS_DIR = "platforms"
# Platforms that run on the host. They are not ports in the sense of the porting guide.
HOST_PLATFORMS = ("posix",)
MARKER = "TODO(port-platform)"
ROOT_FILE = "CMakePresets.json"
BAZEL_PLATFORMS = "bazel/platform/BUILD.bazel"
RTOSES = ("FREERTOS", "THREADX")


def find_root(start: Path) -> Path:
    """Return the first directory at or above start that holds CMakePresets.json."""
    start = Path(start).resolve()
    for candidate in (start, *start.parents):
        if (candidate / ROOT_FILE).is_file():
            return candidate
    raise FileNotFoundError(f"no {ROOT_FILE} at or above {start}")


@dataclass(frozen=True)
class BazelPlatform:
    name: str
    constraint_values: tuple
    flags: tuple
    parents: tuple


def _glob_regex(pattern: str):
    out = []
    i = 0
    while i < len(pattern):
        if pattern.startswith("**/", i):
            out.append("(?:.*/)?")
            i += 3
        elif pattern.startswith("**", i):
            out.append(".*")
            i += 2
        elif pattern[i] == "*":
            out.append("[^/]*")
            i += 1
        elif pattern[i] == "?":
            out.append("[^/]")
            i += 1
        else:
            out.append(re.escape(pattern[i]))
            i += 1
    return re.compile("".join(out) + r"\Z")


def _strings(block: str, attribute: str) -> tuple:
    match = re.search(attribute + r"\s*=\s*\[(.*?)\]", block, re.S)
    return tuple(re.findall(r'"([^"]*)"', match.group(1))) if match else ()


class Repo:
    def __init__(self, root: Path, overlay: dict = None):
        self.root = Path(root)
        self.overlay = dict(overlay or {})
        self._memo = {}

    # --- files -----------------------------------------------------------------------

    def exists(self, rel: str) -> bool:
        rel = rel.rstrip("/")
        if rel in self.overlay:
            return self.overlay[rel] is not None
        if any(k.startswith(rel + "/") and v is not None for k, v in self.overlay.items()):
            return True
        return (self.root / rel).exists()

    def text(self, rel: str) -> str:
        if rel in self.overlay:
            return self.overlay[rel] or ""
        path = self.root / rel
        if not path.is_file():
            return ""
        return path.read_text(encoding="utf-8", errors="replace")

    def lines(self, rel: str) -> list:
        """Lines of a configuration file without blank lines and # or // comment lines."""
        return [
            line
            for line in self.text(rel).splitlines()
            if line.strip() and not line.lstrip().startswith(("#", "//"))
        ]

    def glob(self, pattern: str) -> list:
        found = {p.relative_to(self.root).as_posix() for p in self.root.glob(pattern)}
        regex = _glob_regex(pattern)
        for rel, content in self.overlay.items():
            if content is None:
                found.discard(rel)
            elif regex.match(rel):
                found.add(rel)
        return sorted(found)

    def stub_markers(self, rel_dir: str) -> list:
        hits = []
        for rel in self.glob(rel_dir.rstrip("/") + "/**/*"):
            if not self.exists(rel) or (self.root / rel).is_dir():
                continue
            for number, line in enumerate(self.text(rel).splitlines(), start=1):
                if MARKER in line:
                    hits.append(f"{rel}:{number}")
        return hits

    # --- CMake -----------------------------------------------------------------------

    def _preset_files(self) -> list:
        files, queue = [], [ROOT_FILE]
        while queue:
            rel = queue.pop(0)
            if rel in files:
                continue
            files.append(rel)
            try:
                data = json.loads(self.text(rel) or "{}")
            except json.JSONDecodeError:
                continue
            base = Path(rel).parent
            queue += [(base / inc).as_posix() for inc in data.get("include", [])]
        return files

    def _presets(self, key: str) -> list:
        if key in self._memo:
            return self._memo[key]
        presets = self._memo.setdefault(key, [])
        for rel in self._preset_files():
            try:
                presets += json.loads(self.text(rel) or "{}").get(key, [])
            except json.JSONDecodeError:
                pass
        return presets

    def preset_names(self, kind: str) -> set:
        """Names of the visible presets; kind is configure, build or test."""
        return {p["name"] for p in self._presets(kind + "Presets") if not p.get("hidden")}

    def configure_preset(self, name: str) -> dict:
        """The configure preset with everything it inherits; {} if unknown."""
        by_name = {p["name"]: p for p in self._presets("configurePresets")}

        def resolve(preset_name, seen):
            preset = by_name.get(preset_name)
            if preset is None or preset_name in seen:
                return {}
            parents = preset.get("inherits", [])
            parents = [parents] if isinstance(parents, str) else parents
            merged, variables = {}, {}
            for parent in reversed(parents):
                resolved = resolve(parent, seen | {preset_name})
                variables.update(resolved.get("cacheVariables", {}))
                merged.update(resolved)
            variables.update(preset.get("cacheVariables", {}))
            merged.update(preset)
            merged["cacheVariables"] = variables
            return merged

        return resolve(name, frozenset())

    def cache_variables(self, name: str) -> dict:
        """Cache variables of a configure preset as strings, inherited ones included."""
        variables = self.configure_preset(name).get("cacheVariables", {})
        return {
            k: str(v.get("value", "") if isinstance(v, dict) else v)
            for k, v in variables.items()
        }

    def unit_test_presets(self, mcu: str) -> list:
        return [
            name
            for name in sorted(self.preset_names("configure"))
            if self.cache_variables(name).get("BUILD_EXECUTABLE") == "unitTest"
            and self.cache_variables(name).get("OPENBSW_PLATFORM") == mcu
        ]

    def board_presets(self, board: str) -> dict:
        """RTOS (FREERTOS, THREADX) -> configure preset of the board, found by its cache
        variables and not by its name. Rust variants are not porting steps and are skipped."""
        result = {}
        for preset in self._presets("configurePresets"):
            if preset.get("hidden"):
                continue
            cache = self.cache_variables(preset["name"])
            if (
                cache.get("BUILD_EXECUTABLE") == "referenceApp"
                and cache.get("BUILD_TARGET_PLATFORM", "").lower() == board
                and cache.get("BUILD_TARGET_RTOS") in RTOSES
                and cache.get("BUILD_RUST", "OFF") != "ON"
            ):
                result.setdefault(cache["BUILD_TARGET_RTOS"], preset["name"])
        return result

    def options(self, board: str) -> dict:
        """Options.cmake of the board: variable -> first value."""
        text = "\n".join(self.lines(f"{BOARDS_DIR}/{board}/Options.cmake"))
        return {
            name: value
            for name, value in re.findall(r'set\(\s*(\w+)\s+"?([^"\s)]*)"?', text)
        }

    # --- Bazel -----------------------------------------------------------------------

    def bazel_platforms(self) -> dict:
        text = "\n".join(self.lines(BAZEL_PLATFORMS))
        platforms = {}
        for block in re.split(r"^platform\(", text, flags=re.M)[1:]:
            name = re.search(r'name\s*=\s*"([^"]*)"', block)
            if not name:
                continue
            platforms[name.group(1)] = BazelPlatform(
                name.group(1),
                _strings(block, "constraint_values"),
                _strings(block, "flags"),
                _strings(block, "parents"),
            )
        return platforms

    def firmware_platforms(self, board: str) -> list:
        """Platforms whose flags point into the board folder, and their children."""
        platforms = self.bazel_platforms()
        needle = re.compile(rf"//{BOARDS_DIR}/{re.escape(board)}[/:]")
        selected = [p.name for p in platforms.values() if any(needle.search(f) for f in p.flags)]
        changed = True
        while changed:
            changed = False
            for p in platforms.values():
                if p.name not in selected and any(par.lstrip(":") in selected for par in p.parents):
                    selected.append(p.name)
                    changed = True
        return [platforms[name] for name in platforms if name in selected]

    def bazelrc_configs(self) -> dict:
        """Config name -> platform name, for every build:<config> --platforms= line."""
        configs = {}
        for line in self.lines(".bazelrc"):
            match = re.match(r"\s*build:(\S+)\s+--platforms=//bazel/platform:(\S+)", line)
            if match:
                configs[match.group(1)] = match.group(2)
        return configs
