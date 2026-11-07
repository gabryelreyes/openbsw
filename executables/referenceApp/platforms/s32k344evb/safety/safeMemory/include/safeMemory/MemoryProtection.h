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

#include <cstdint>

namespace safety
{
/**
 * Write protection of the safety RAM and the safety task stack with the
 * Cortex-M7 core MPU. Two regions are used, everything else is covered by
 * the default memory map (privileged background region). All code runs
 * privileged, so the regions switch between read only and full access for
 * everybody.
 */
class MemoryProtection
{
public:
    // [PUBLIC_API_START]
    /**
     * Defines the memory regions with distinct attributes and access permissions by setting
     * the region descriptors.
     */
    static void init();
    /**
     * Changes the access permission for protected RAM region(FUSA_REGION) to full
     * access(read/write, never execute).
     */
    static void fusaGateOpen();
    /**
     * Changes the access permission for protected RAM region(FUSA_REGION) to read only
     * access(read/no write, never execute).
     */
    static void fusaGateClose();
    /**
     * Returns the access permission status of protected RAM region(FUSA_REGION) and provides
     * full access(read/write, never execute).
     * \return true if FUSA_REGION has read only access
     * \return false if FUSA_REGION has full access
     */
    static bool fusaGateGetLockAndUnlock();
    /**
     * Restores the previous access right of the FUSA_REGION.
     * \param gateLocked stores the old access permission of FUSA_REGION
     */
    static void fusaGateRestoreLock(bool gateLocked);
    /**
     * Checks whether the FUSA_REGION has read only access(read/no write, never execute).
     * \return true if region is locked
     * \return false if region has full access
     */
    static bool fusaGateIsLocked();
    static void fusaTaskStackCloseIsr();
    static void fusaTaskStackOpenIsr();
    /**
     * Verifies whether all the memory regions are configured correctly.
     * \param failed_region the first deviating region, or MEMMANAGE_FAULT_CHECK
     * \return true if the region is configured correctly
     * \return false if there is a deviation in configuration of the region
     */
    static bool areRegionsConfiguredCorrectly(uint8_t& failed_region);
    // [PUBLIC_API_END]
    /** Region of the protected RAM (.mpu_bss), the gated region. */
    static constexpr uint8_t FUSA_REGION           = 0U;
    /** Region of the safety task stack, closed while a wrapped ISR runs. */
    static constexpr uint8_t SAFETY_STACK_REGION   = 1U;
    /**
     * Value of failed_region when the MemManage exception is no longer enabled
     * (violations would escalate to the hard fault).
     */
    static constexpr uint8_t MEMMANAGE_FAULT_CHECK = 0xFFU;
};

} // namespace safety
