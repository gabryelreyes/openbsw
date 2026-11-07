/********************************************************************************
 * Copyright (c) 2026 Accenture
 *
 * This program and the accompanying materials are made available under the
 * terms of the Apache License Version 2.0 which is available at
 * https://www.apache.org/licenses/LICENSE-2.0
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/

#include "safeSbc/SafeSbc.h"

#include "safeSbc/SbcAccess.h"

#include <reset/softwareSystemReset.h>

#include <cstdio>

namespace safety
{
using ::fs26::Fs26Watchdog;

void SafeSbc::cyclic()
{
    Fs26Watchdog& watchdog = ::platform::getSbcWatchdog();
    (void)watchdog.refresh();

    switch (watchdog.getState())
    {
        case Fs26Watchdog::State::FAILED:
        {
            Fs26Watchdog::FailReason const reason = watchdog.getDiagnostics().failReason;
            if (reason == Fs26Watchdog::FailReason::REFRESH)
            {
                // The link worked and broke. A reset starts over with the
                // device identification; if the link stays dead the next boot
                // reports it without resetting again.
                (void)printf("FS26 watchdog refresh failed, resetting\r\n");
                softwareSystemReset();
            }
            if (!_notRunningReported)
            {
                (void)printf("FS26 watchdog not running: %s\r\n", Fs26Watchdog::toString(reason));
                _notRunningReported = true;
            }
            break;
        }
        case Fs26Watchdog::State::UNINIT:
        {
            if (!_notRunningReported)
            {
                (void)printf("FS26 watchdog not initialized\r\n");
                _notRunningReported = true;
            }
            break;
        }
        case Fs26Watchdog::State::DEGRADED:
        {
            if (!_degradedReported)
            {
                (void)printf("FS26 watchdog degraded: configuration or answers rejected\r\n");
                _degradedReported = true;
            }
            break;
        }
        default:
        {
            break;
        }
    }
}

} // namespace safety
