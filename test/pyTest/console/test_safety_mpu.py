# *******************************************************************************
# Copyright (c) 2026 Accenture
#
# This program and the accompanying materials are made available under the
# terms of the Apache License Version 2.0 which is available at
# https://www.apache.org/licenses/LICENSE-2.0
#
# SPDX-License-Identifier: Apache-2.0
# *******************************************************************************

import pytest


# The safety console commands need PLATFORM_SUPPORT_IO and PLATFORM_SUPPORT_MPU.
# On the S32K344 a write to the protected RAM raises a MemManage fault whose
# handler logs the fault status registers and resets the board; the S32K148
# reports the violation on another path, so the test is limited to the S32K344.
@pytest.mark.skip_if("'s32k344' not in target")
def test_console_safety_mpu(target_session):
    capserial = target_session.capserial()
    assert capserial.wait_for_boot_complete()

    # The safety group exists only with PLATFORM_SUPPORT_MPU on; probe the
    # help output instead of failing on an image built without it.
    capserial.clear()
    capserial.send_command(b"help\n")
    (available, _, _) = capserial.read_until(
        [b"Commands to test safety features"], timeout=2.0
    )
    if not available:
        pytest.skip("safety console commands not built in (PLATFORM_SUPPORT_MPU off)")

    capserial.clear()
    # The target resets before "Console command succeeded" is printed: wait for
    # the fault handler line instead and do not retry the command.
    fault_reported = capserial.send_command(
        b"safety mpu\n", expected=b"MemManage_Handler", timeout=2.0, max_retries=0
    )
    capserial.mark_not_booted()
    assert fault_reported
    assert capserial.wait_for_boot_complete()

    # the console is usable again after the reset
    capserial.clear()
    assert capserial.send_command(b"help\n")
