/********************************************************************************
 * Copyright (c) 2026 Accenture
 *
 * This program and the accompanying materials are made available under the
 * terms of the Apache License Version 2.0 which is available at
 * https://www.apache.org/licenses/LICENSE-2.0
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/

#include "watchdog/Watchdog.h"

#include <interrupts/SuspendResumeAllInterruptsScopedLock.h>
#include <mcu/mcu.h>

#include <etl/platform.h>

namespace safety
{
namespace bsp
{
namespace
{
// SR keys: the soft unlock sequence and the fixed service sequence (CR[SMD] = 0)
constexpr uint32_t UNLOCK_KEY_1  = 0xC520U;
constexpr uint32_t UNLOCK_KEY_2  = 0xD928U;
constexpr uint32_t SERVICE_KEY_1 = 0xA602U;
constexpr uint32_t SERVICE_KEY_2 = 0xB480U;

// CR fields owned by the driver; the initiator access bits MAP0-7 and the reserved bits are
// kept as they are.
constexpr uint32_t CR_CONFIG_MASK = SWT_CR_SMD_MASK | SWT_CR_RIA_MASK | SWT_CR_WND_MASK
                                    | SWT_CR_ITR_MASK | SWT_CR_HLK_MASK | SWT_CR_SLK_MASK
                                    | SWT_CR_STP_MASK | SWT_CR_FRZ_MASK | SWT_CR_WEN_MASK;

constexpr uint32_t IRQ_WORD = static_cast<uint32_t>(SWT0_IRQn) >> 5U;
constexpr uint32_t IRQ_BIT  = 1U << (static_cast<uint32_t>(SWT0_IRQn) & 0x1FU);
} // namespace

uint32_t Watchdog::watchdogServiceCounter = 0U;

uint32_t Watchdog::timeoutValue(uint32_t const timeout, uint32_t const clockSpeed)
{
    return (clockSpeed / 1000U) * timeout;
}

uint32_t Watchdog::controlValue(bool const interruptActive)
{
    // - fixed service sequence (SMD = 0), no window mode
    // - an invalid access (wrong key, 8/16 bit access) requests a reset (RIA)
    // - FRZ: the counter is frozen while the core is halted by the debugger. Set
    //   DCM_GPR DCMRWD6[SWT0_DBG_DIS_CM7_0] to let it run under the debugger.
    // - the counter keeps running in standby (STP = 0)
    // - the configuration is soft locked; the hard lock is never set so that the watchdog
    //   can still be disabled before an orderly reset
    uint32_t control = SWT_CR_RIA_MASK | SWT_CR_FRZ_MASK | SWT_CR_SLK_MASK | SWT_CR_WEN_MASK;
    if (interruptActive)
    {
        // interrupt on the first timeout, reset on the second consecutive timeout
        control |= SWT_CR_ITR_MASK;
    }
    return control;
}

void Watchdog::unlock()
{
    if ((IP_SWT_0->CR & SWT_CR_SLK_MASK) != 0U)
    {
        IP_SWT_0->SR = SWT_SR_WSC(UNLOCK_KEY_1);
        IP_SWT_0->SR = SWT_SR_WSC(UNLOCK_KEY_2);
    }
}

void Watchdog::reload()
{
    IP_SWT_0->SR = SWT_SR_WSC(SERVICE_KEY_1);
    IP_SWT_0->SR = SWT_SR_WSC(SERVICE_KEY_2);
}

void Watchdog::enableWatchdog(
    uint32_t const timeout, bool const interruptActive, uint32_t const clockSpeed)
{
    ETL_MAYBE_UNUSED const ::interrupts::SuspendResumeAllInterruptsScopedLock lock;

    unlock();
    // The timeout and the mode are changed with the watchdog disabled.
    IP_SWT_0->CR         = IP_SWT_0->CR & ~SWT_CR_WEN_MASK;
    // The boot ROM may leave the timeout flag set: clear it (write 1 to clear) together with a
    // pending interrupt so that enabling the interrupt mode does not report a stale timeout.
    IP_SWT_0->IR         = SWT_IR_TIF_MASK;
    NVIC->ICPR[IRQ_WORD] = IRQ_BIT;
    if (interruptActive)
    {
        NVIC->ISER[IRQ_WORD] = IRQ_BIT;
    }
    else
    {
        NVIC->ICER[IRQ_WORD] = IRQ_BIT;
    }
    IP_SWT_0->TO = timeoutValue(timeout, clockSpeed);
    IP_SWT_0->CR = (IP_SWT_0->CR & ~CR_CONFIG_MASK) | controlValue(interruptActive);
    // Enabling loads the counter with the timeout. The service sequence reloads it in any
    // case, because a disable and enable within a few counter clock cycles may not be seen by
    // the counter clock domain. Not counted as a service.
    reload();
}

void Watchdog::disableWatchdog()
{
    ETL_MAYBE_UNUSED const ::interrupts::SuspendResumeAllInterruptsScopedLock lock;

    unlock();
    IP_SWT_0->CR         = IP_SWT_0->CR & ~SWT_CR_WEN_MASK;
    NVIC->ICER[IRQ_WORD] = IRQ_BIT;
    IP_SWT_0->IR         = SWT_IR_TIF_MASK;
    NVIC->ICPR[IRQ_WORD] = IRQ_BIT;
}

void Watchdog::serviceWatchdog()
{
    ETL_MAYBE_UNUSED const ::interrupts::SuspendResumeAllInterruptsScopedLock lock;

    watchdogServiceCounter++;

    reload();
}

bool Watchdog::checkWatchdogConfiguration(uint32_t const timeout, uint32_t const clockSpeed)
{
    uint32_t const control       = IP_SWT_0->CR;
    bool const interruptActive   = ((control & SWT_CR_ITR_MASK) != 0U);
    bool const isWdConfigValid   = ((control & CR_CONFIG_MASK) == controlValue(interruptActive));
    bool const isWdTimeoutValid  = (IP_SWT_0->TO == timeoutValue(timeout, clockSpeed));
    // in interrupt mode the first timeout must reach the interrupt handler
    bool const isInterruptRouted = (!interruptActive) || ((NVIC->ISER[IRQ_WORD] & IRQ_BIT) != 0U);

    return (isWdConfigValid && isWdTimeoutValid && isInterruptRouted);
}

uint32_t Watchdog::getWatchdogServiceCounter() { return watchdogServiceCounter; }

bool Watchdog::isResetFromWatchdog() { return (IP_MC_RGM->FES & MC_RGM_FES_SWT0_RST_MASK) != 0U; }

void Watchdog::clearResetFlag()
{
    // write 1 to clear, the other reset flags are left as they are
    IP_MC_RGM->FES = MC_RGM_FES_SWT0_RST_MASK;
}

} // namespace bsp
} // namespace safety
