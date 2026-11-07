/********************************************************************************
 * Copyright (c) 2026 Accenture
 *
 * This program and the accompanying materials are made available under the
 * terms of the Apache License Version 2.0 which is available at
 * https://www.apache.org/licenses/LICENSE-2.0
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/

// Fake of the interrupt lock used by the safeMemory module. Counts the
// acquisitions so that the test can verify that every access to the MPU
// region registers runs with interrupts suspended.

#pragma once

#include <cstdint>

namespace interrupts
{
class SuspendResumeAllInterruptsScopedLock
{
public:
    SuspendResumeAllInterruptsScopedLock()
    {
        ++acquisitions;
        ++depth;
    }

    ~SuspendResumeAllInterruptsScopedLock() { --depth; }

    static uint32_t acquisitions;
    static uint32_t depth;
};
} // namespace interrupts
