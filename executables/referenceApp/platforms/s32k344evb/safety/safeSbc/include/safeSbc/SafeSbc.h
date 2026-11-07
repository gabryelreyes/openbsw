/********************************************************************************
 * Copyright (c) 2026 Accenture
 *
 * This program and the accompanying materials are made available under the
 * terms of the Apache License Version 2.0 which is available at
 * https://www.apache.org/licenses/LICENSE-2.0
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/

#pragma once

namespace safety
{
/**
 * Cyclic service of the FS26 system basis chip watchdog from the safety task.
 *
 * Every call refreshes the external watchdog once; with the 16 ms window of
 * the board configuration it is called from the 10 ms safety cycle. The
 * driver state is evaluated afterwards: a watchdog that fails after it was
 * running (consecutive refresh failures, the SPI link is gone) resets the
 * MCU; a watchdog that could not be started (no device, wrong device, SPI
 * dead at boot) or runs degraded (configuration or answers rejected) is
 * reported once and left to the FS26.
 *
 * The object only holds report flags, zero-initialized and written from
 * cyclic() only, so it can be placed in protected safety RAM once the board
 * has one.
 */
class SafeSbc
{
public:
    SafeSbc() = default;

    void cyclic();

private:
    bool _degradedReported   = false;
    bool _notRunningReported = false;
};

} // namespace safety
