/********************************************************************************
 * Copyright (c) 2026 Accenture
 *
 * This program and the accompanying materials are made available under the
 * terms of the Apache License Version 2.0 which is available at
 * https://www.apache.org/licenses/LICENSE-2.0
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/

#include "reset/softwareSystemReset.h"

#include <mcu/mcu.h>

#include <etl/infinite_loop.h>

#include <cinttypes>
#include <cstdio>

namespace
{
/**
 * Common fault path: log the fault status registers of the Cortex-M7 and
 * reset the system. printf is used because the logger would not output
 * anything before the reset; the terminal UART writes are polled.
 *
 * CFSR holds the MemManage (bits 0-7), BusFault (8-15) and UsageFault (16-31)
 * status, MMFAR/BFAR the faulting address if MMARVALID/BFARVALID is set and
 * HFSR.FORCED marks a fault that escalated to the hard fault.
 */
[[noreturn]] void handleFault(char const* const handlerName)
{
    printf(
        "%s CFSR=0x%08" PRIx32 " HFSR=0x%08" PRIx32 " MMFAR=0x%08" PRIx32 " BFAR=0x%08" PRIx32
        "\r\n",
        handlerName,
        static_cast<uint32_t>(SCB->CFSR),
        static_cast<uint32_t>(SCB->HFSR),
        static_cast<uint32_t>(SCB->MMFAR),
        static_cast<uint32_t>(SCB->BFAR));
    softwareSystemReset();
    etl::infinite_loop();
}
} // namespace

extern "C"
{
/** Vector 4: MPU access violation (DACCVIOL/IACCVIOL/MSTKERR/MUNSTKERR). */
void MemManage_Handler() { handleFault("MemManage_Handler"); }

/** Vector 3: escalated faults and faults inside an interrupt locked section. */
void HardFault_Handler() { handleFault("HardFault_Handler"); }

/** Vector 5: bus errors, e.g. an access to an unmapped address. */
void BusFault_Handler() { handleFault("BusFault_Handler"); }

/** Vector 6: undefined instruction, invalid state, division by zero. */
void UsageFault_Handler() { handleFault("UsageFault_Handler"); }

} // extern "C"
