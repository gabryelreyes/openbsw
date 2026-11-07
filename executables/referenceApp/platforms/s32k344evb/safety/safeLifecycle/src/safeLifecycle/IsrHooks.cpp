/********************************************************************************
 * Copyright (c) 2026 Accenture
 *
 * This program and the accompanying materials are made available under the
 * terms of the Apache License Version 2.0 which is available at
 * https://www.apache.org/licenses/LICENSE-2.0
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/

#include "safeLifecycle/IsrHooks.h"

#include <interrupts/SuspendResumeAllInterruptsScopedLock.h>
#include <mcu/mcu.h>
#include <safeMemory/MemoryProtection.h>
#include <safeMemory/ProtectedRamScopedUnlock.h>

#include <cstdint>

uint32_t counterSafeIsrHook;

namespace
{
/**
 * With lazy floating point context saving (FPCCR.LSPEN, set by the FreeRTOS
 * port) the core reserves space for s0-s15/FPSCR in the exception frame on
 * the interrupted task's stack but writes the registers only when the first
 * floating point instruction of the ISR executes. That write would hit the
 * safety task stack after the hook closed it, so the pending save is forced
 * here, while the stack region is still writeable.
 */
inline void completePendingFloatingPointContextSave()
{
    if ((FPU->FPCCR & FPU_FPCCR_LSPACT_Msk) != 0U)
    {
        __asm volatile("vmov.f32 s0, s0" ::: "memory");
    }
}
} // namespace

extern "C"
{
void resetCounterSafeIsrHook() { counterSafeIsrHook = 0U; }

void SafePreIsrHook()
{
    ::interrupts::SuspendResumeAllInterruptsScopedLock const lock;

    if (counterSafeIsrHook > 0)
    {
        ::safety::ProtectedRamScopedUnlock_WithoutIsrLock const unlockRam;
        ++counterSafeIsrHook;
    }
    else
    {
        if (!::safety::MemoryProtection::fusaGateIsLocked())
        {
            counterSafeIsrHook = 1U;
            completePendingFloatingPointContextSave();
            ::safety::MemoryProtection::fusaTaskStackCloseIsr();
            ::safety::MemoryProtection::fusaGateClose();
        }
    }
}

void SafePostIsrHook()
{
    ::interrupts::SuspendResumeAllInterruptsScopedLock const lock;

    if (counterSafeIsrHook > 1)
    {
        ::safety::ProtectedRamScopedUnlock_WithoutIsrLock const unlockRam;
        --counterSafeIsrHook;
    }
    else if (counterSafeIsrHook == 1)
    {
        ::safety::MemoryProtection::fusaTaskStackOpenIsr();
        ::safety::MemoryProtection::fusaGateOpen();
        counterSafeIsrHook = 0U;
    }
}
}
