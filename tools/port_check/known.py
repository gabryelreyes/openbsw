# *******************************************************************************
# Copyright (c) 2026 Accenture
#
# This program and the accompanying materials are made available under the
# terms of the Apache License Version 2.0 which is available at
# https://www.apache.org/licenses/LICENSE-2.0
#
# SPDX-License-Identifier: Apache-2.0
# *******************************************************************************

"""Inconsistencies of the repository that the check reports and that are not fixed yet.

They are recorded here, and not excused in the checks, so that they stay visible (result
KNOWN) without blocking CI. A record that no longer matches a finding is a FAIL: remove it
as soon as the repository is fixed. Do not add a record to get a new port through.

    port (board, or MCU if checked without a board) -> step id -> substring of each finding
"""

KNOWN_FILE = "tools/port_check/known.py"

KNOWN_FINDINGS = {
    # Options.cmake sets PLATFORM_SUPPORT_MIDDLEWARE ON, the Bazel platform s32k148 sets
    # features:middleware=false.
    "s32k148evb": {"board-5-features": ["PLATFORM_SUPPORT_MIDDLEWARE"]},
}
