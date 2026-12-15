# *******************************************************************************
# Copyright (c) 2026 Accenture
#
# This program and the accompanying materials are made available under the
# terms of the Apache License Version 2.0 which is available at
# https://www.apache.org/licenses/LICENSE-2.0
#
# SPDX-License-Identifier: Apache-2.0
# *******************************************************************************

import json
import sys
import unittest
from pathlib import Path

# the scripts are plain modules in the parent folder
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from repo import MARKER, Repo, find_root

ROOT = find_root(Path(__file__).resolve())
R = Repo(ROOT)


class TestRepoFacts(unittest.TestCase):
    def test_unit_test_presets(self):
        self.assertEqual(
            sorted(R.unit_test_presets("stm32")),
            ["tests-stm32-debug", "tests-stm32-release"],
        )

    def test_preset_names_per_kind(self):
        for kind in ("configure", "build", "test"):
            self.assertIn("tests-stm32-debug", R.preset_names(kind))
        self.assertNotIn("nucleo-g474re-freertos", R.preset_names("test"))

    def test_board_presets_not_by_name(self):
        self.assertEqual(
            R.board_presets("s32k148evb"),
            {"FREERTOS": "s32k148-freertos", "THREADX": "s32k148-threadx"},
        )

    def test_options(self):
        o = R.options("nucleo_g474re")
        self.assertEqual(
            (o["OPENBSW_PLATFORM"], o["PLATFORM_SUPPORT_CAN"], o["PLATFORM_SUPPORT_IO"]),
            ("stm32", "ON", "OFF"),
        )

    def test_firmware_platforms(self):
        self.assertEqual(
            sorted(p.name for p in R.firmware_platforms("nucleo_g474re")),
            ["stm32g4", "stm32g4_threadx"],
        )

    def test_bazel_platform_fields(self):
        p = R.bazel_platforms()["stm32g4_unit_test"]
        self.assertEqual(p.constraint_values, ("//bazel/platform/constraints/soc:stm32g4",))
        self.assertEqual(p.parents, (":posix_unit_test",))

    def test_bazelrc(self):
        self.assertEqual(R.bazelrc_configs()["stm32g4_unit_test"], "stm32g4_unit_test")

    def test_inherited_preset(self):
        presets = {
            "configurePresets": [
                {
                    "name": "_demo-base",
                    "hidden": True,
                    "cacheVariables": {
                        "BUILD_EXECUTABLE": "referenceApp",
                        "BUILD_TARGET_PLATFORM": "DEMO",
                    },
                },
                {
                    "name": "demo-freertos",
                    "inherits": "_demo-base",
                    "cacheVariables": {"BUILD_TARGET_RTOS": "FREERTOS"},
                },
            ]
        }
        repo = Repo(ROOT, {"CMakePresets.json": json.dumps(presets)})
        self.assertEqual(repo.board_presets("demo"), {"FREERTOS": "demo-freertos"})

    def test_commented_bazelrc(self):
        repo = Repo(ROOT, {".bazelrc": "# build:x --platforms=//bazel/platform:x\n"})
        self.assertNotIn("x", repo.bazelrc_configs())

    def test_lines_drop_comments_and_blanks(self):
        repo = Repo(ROOT, {"a.yml": "# c\n\n  - preset: p\n  // d\n"})
        self.assertEqual(repo.lines("a.yml"), ["  - preset: p"])

    def test_find_root_from_subdir(self):
        self.assertEqual(find_root(ROOT / "platforms/stm32/bsp"), ROOT)

    def test_find_root_outside_repo(self):
        with self.assertRaises(FileNotFoundError):
            find_root(Path("/"))

    def test_overlay_delete(self):
        rel = "platforms/stm32/CMakeLists.txt"
        repo = Repo(ROOT, {rel: None})
        self.assertTrue(R.exists(rel))
        self.assertFalse(repo.exists(rel))
        self.assertEqual(repo.text(rel), "")
        self.assertNotIn(rel, repo.glob("platforms/stm32/*"))

    def test_overlay_add_and_markers(self):
        rel = "platforms/stm32/bsp/bspTimer/src/New.cpp"
        repo = Repo(ROOT, {rel: "int a;\n// " + MARKER + ": implement\n"})
        self.assertIn(rel, repo.glob("platforms/stm32/bsp/bspTimer/src/*"))
        self.assertEqual(repo.stub_markers("platforms/stm32/bsp/bspTimer"), [rel + ":2"])
        self.assertEqual(R.stub_markers("platforms/stm32"), [])

    def test_exists_directory(self):
        self.assertTrue(R.exists("platforms/stm32/bsp"))


if __name__ == "__main__":
    unittest.main()
