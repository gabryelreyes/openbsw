/********************************************************************************
 * Copyright (c) 2026 Accenture
 *
 * This program and the accompanying materials are made available under the
 * terms of the Apache License Version 2.0 which is available at
 * https://www.apache.org/licenses/LICENSE-2.0
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/

#include "safeMemory/SafeMemory.h"

#include <safeMemory/MemoryProtection.h>
#include <safeMemory/mpu.h>
#include <safeSupervisor/SafeSupervisor.h>

namespace safety
{
namespace safe_memory
{
void cyclic()
{
    if (!mpu::isGlobalEnabled())
    {
        auto& supervisor = safety::SafeSupervisor::getInstance();
        supervisor.mpuEnableMonitor.trigger(mpu::control());
    }
    uint8_t failed_region = 0U;
    if (!MemoryProtection::areRegionsConfiguredCorrectly(failed_region))
    {
        auto& supervisor = safety::SafeSupervisor::getInstance();
        supervisor.mpuConfigMonitor.trigger(failed_region);
    }
}

} // namespace safe_memory
} // namespace safety
