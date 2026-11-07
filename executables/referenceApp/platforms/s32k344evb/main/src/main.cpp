/********************************************************************************
 * Copyright (c) 2026 Accenture
 *
 * This program and the accompanying materials are made available under the
 * terms of the Apache License Version 2.0 which is available at
 * https://www.apache.org/licenses/LICENSE-2.0
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/

#include "lifecycle/StaticBsp.h"
#include "systems/BspSystem.h"

#include <etl/alignment.h>

#include "async/Config.h"
#include "clock/clockConfig.h"
#include "mcu/mcu.h"

#ifdef PLATFORM_SUPPORT_CAN
#include "systems/CanSystem.h"

#include "interrupt_manager.h"
#endif

#include <lifecycle/LifecycleManager.h>
#include <safeSupervisor/SafeSupervisor.h>

#ifdef PLATFORM_SUPPORT_MPU
#include <safeMemory/MemoryProtection.h>
#include <safeMemory/SafetyShell.h>
#endif

#ifdef PLATFORM_SUPPORT_WATCHDOG
#include <safeWatchdog/SafeWatchdog.h>

#include <cinttypes>
#include <cstdio>

extern ::safety::SafeWatchdog safeWatchdog;
#endif

extern void app_main();

extern "C"
{
/**
 * Called from the startup code before the C/C++ runtime is initialized:
 * no globals may be touched here.
 */
void boardInit()
{
    /* Disable the SWT0 watchdog, which is enabled out of reset when booting
     * through the debugger (boot ROM default timeout 25 ms). With
     * PLATFORM_SUPPORT_WATCHDOG main() configures and enables it again; a
     * reset by the watchdog passes here as well, so the escalation counter
     * below is cleared on every boot. */
    if ((IP_SWT_0->CR & SWT_CR_SLK_MASK) != 0U)
    {
        IP_SWT_0->SR = 0xC520U;
        IP_SWT_0->SR = 0xD928U;
    }
    IP_SWT_0->CR = IP_SWT_0->CR & ~SWT_CR_WEN_MASK;

    /* Clear the functional reset escalation counter (write 1 to clear).
     * MC_RGM counts the functional resets since the last destructive reset
     * and the device no longer comes up after the 8th one, so every software
     * reset (softwareSystemReset() goes through MC_ME as a functional reset)
     * would otherwise bring the board closer to a lock-up that only a
     * destructive or external reset clears. Only a debugger reset clears the
     * counter implicitly. */
    IP_MC_RGM->FREC = MC_RGM_FREC_FREC_MASK;

    configurePll();

    /* Deliver bus and usage faults to their handlers (os/isr/isr_sys.cpp)
     * instead of escalating them to the hard fault. The MemManage fault is
     * enabled together with the MPU. */
    SCB->SHCSR |= SCB_SHCSR_BUSFAULTENA_Msk | SCB_SHCSR_USGFAULTENA_Msk;

    SCB_EnableICache();
    SCB_EnableDCache();
}

/**
 * Callout from the FreeRTOS port when the scheduler starts to set up
 * application interrupts.
 */
void setupApplicationsIsr(void)
{
#ifdef PLATFORM_SUPPORT_CAN
    /* FlexCAN0 message buffers 0-31 (RX and TX share this line on the
     * S32K344). The bus off line (FlexCAN0_0_IRQn) stays disabled, bus off
     * is polled; message buffers 32-95 are not used. */
    SYS_SetPriority(FlexCAN0_1_IRQn, 8);

    SYS_EnableIRQ(FlexCAN0_1_IRQn);

    ENABLE_INTERRUPTS();
#endif
}
} // extern "C"

namespace platform
{
StaticBsp staticBsp;

StaticBsp& getStaticBsp() { return staticBsp; }

::etl::typed_storage<::systems::BspSystem> bspSystem;

#ifdef PLATFORM_SUPPORT_CAN
::etl::typed_storage<::systems::CanSystem> canSystem;
#endif // PLATFORM_SUPPORT_CAN

/**
 * Callout from main application to give platform the chance to add a
 * ::lifecycle::ILifecycleComponent to the \p lifecycleManager at a given \p level.
 */
void platformLifecycleAdd(::lifecycle::LifecycleManager& lifecycleManager, uint8_t const level)
{
    if (level == 1U)
    {
        lifecycleManager.addComponent("bsp", bspSystem.create(TASK_BSP, staticBsp), level);
    }
    if (level == 2U)
    {
#ifdef PLATFORM_SUPPORT_CAN
        lifecycleManager.addComponent("can", canSystem.create(TASK_CAN, staticBsp), level);
#endif // PLATFORM_SUPPORT_CAN
    }
    (void)lifecycleManager;
    (void)level;
}
} // namespace platform

#ifdef PLATFORM_SUPPORT_CAN
namespace systems
{
::can::ICanSystem& getCanSystem() { return *::platform::canSystem; }
} // namespace systems
#endif // PLATFORM_SUPPORT_CAN

namespace
{
/**
 * Starts the SWT0 watchdog as early as possible; from here on the safety
 * cyclic must service it. The SWT has no counter test mode, so there is no
 * watchdog startup test on this platform.
 */
void enableWatchdog()
{
#ifdef PLATFORM_SUPPORT_WATCHDOG
    safeWatchdog.enableMcuWatchdog();
#endif
}

/**
 * Prints the reset cause: the MC_RGM destructive (DES) and functional (FES)
 * reset status, e.g. FES bit 6 SWT0_RST for a reset by the watchdog, bit 29
 * SW_FUNC for softwareSystemReset(). The flags are sticky until a power-on
 * reset, so they are cleared (write 1 to clear) once printed: the next boot
 * reports only its own cause.
 */
void printResetCause()
{
#ifdef PLATFORM_SUPPORT_WATCHDOG
    uint32_t const destructiveStatus = IP_MC_RGM->DES;
    uint32_t const functionalStatus  = IP_MC_RGM->FES;
    printf(
        "main(RGM::DES 0x%" PRIx32 " FES 0x%" PRIx32 ")\r\n", destructiveStatus, functionalStatus);
    IP_MC_RGM->DES = destructiveStatus;
    IP_MC_RGM->FES = functionalStatus;
#endif
}
} // namespace

int main()
{
#ifdef PLATFORM_SUPPORT_MPU
    /* The MPU is configured before anything writes to the protected RAM: the
     * supervisor lives there and is constructed inside the safety shell. */
    ::safety::MemoryProtection::init();
    {
        ::safety::SafetyShell const safetyShell;
        ::safety::safeSupervisorConstructor.construct();
        enableWatchdog();
    }
#else
    ::safety::safeSupervisorConstructor.construct();
    enableWatchdog();
#endif
    ::platform::staticBsp.init();
    printResetCause();
    app_main(); // entry point for the generic part
    return (1); // we never reach this point
}
