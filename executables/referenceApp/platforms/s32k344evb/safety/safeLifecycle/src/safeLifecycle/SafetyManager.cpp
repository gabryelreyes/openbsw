/********************************************************************************
 * Copyright (c) 2025 Accenture
 *
 * This program and the accompanying materials are made available under the
 * terms of the Apache License Version 2.0 which is available at
 * https://www.apache.org/licenses/LICENSE-2.0
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/

#include "safeLifecycle/SafetyManager.h"

#include <safeSupervisor/SafeSupervisor.h>
#include <safeUtils/SafetyLogger.h>

#ifdef PLATFORM_SUPPORT_MPU
#include <safeLifecycle/IsrHooks.h>
#include <safeMemory/MemoryProtection.h>
#include <safeMemory/ProtectedRamScopedUnlock.h>
#include <safeMemory/SafeMemory.h>
#include <safeMemory/SafetyShell.h>
#endif

#ifdef PLATFORM_SUPPORT_WATCHDOG
#include <safeWatchdog/SafeWatchdog.h>

// Enabled in main(); SafetyManager::init() enables it again with a fresh timeout and
// SafetyManager::cyclic() services it.
::safety::SafeWatchdog safeWatchdog;
#endif

namespace safety
{

using ::util::logger::Logger;
using ::util::logger::SAFETY;

void SafetyManager::init()
{
    Logger::debug(SAFETY, "SafetyManager initialized");
#ifdef PLATFORM_SUPPORT_MPU
    {
        SafetyShell const safetyShell;
        resetCounterSafeIsrHook();
#ifdef PLATFORM_SUPPORT_WATCHDOG
        safeWatchdog.init();
#endif
    }
#elif defined(PLATFORM_SUPPORT_WATCHDOG)
    safeWatchdog.init();
#endif
}

void SafetyManager::run() {}

void SafetyManager::shutdown() {}

void SafetyManager::cyclic()
{
#ifdef PLATFORM_SUPPORT_MPU
    // The supervisor lives in the protected RAM: every access below runs
    // inside the scoped unlock, the lock state is checked on enter and leave.
    bool const safeRamLockStatusOnEnter = MemoryProtection::fusaGateIsLocked();
    ProtectedRamScopedUnlock const protectedRamUnlock;
#endif
    auto& supervisor = SafeSupervisor::getInstance();
#ifdef PLATFORM_SUPPORT_MPU
    supervisor.mpuStatusCheckOnEnterMonitor.check(safeRamLockStatusOnEnter);
#endif
    supervisor.safetyManagerSequenceMonitor.hit(
        SafeSupervisor::SafetyManagerSequence::SAFETY_MANAGER_ENTER);

#ifdef PLATFORM_SUPPORT_WATCHDOG
    ++_counter;
    if (_counter >= WATCHDOG_CYCLIC_COUNTER)
    {
        supervisor.safeWatchdogSequenceMonitor.hit(SafeSupervisor::EnterLeaveSequence::ENTER);
        safeWatchdog.cyclic();
        _counter = 0U;
    }
#endif

    // Cyclic safety checks
#ifdef PLATFORM_SUPPORT_MPU
    safe_memory::cyclic();
#endif

    supervisor.safetyManagerSequenceMonitor.hit(
        SafeSupervisor::SafetyManagerSequence::SAFETY_MANAGER_LEAVE);
#ifdef PLATFORM_SUPPORT_MPU
    bool const safeRamLockStatusOnLeave = MemoryProtection::fusaGateIsLocked();
    supervisor.mpuStatusCheckOnLeaveMonitor.check(safeRamLockStatusOnLeave);
#endif
}
} // namespace safety
