/********************************************************************************
 * Copyright (c) 2026 Accenture
 *
 * This program and the accompanying materials are made available under the
 * terms of the Apache License Version 2.0 which is available at
 * https://www.apache.org/licenses/LICENSE-2.0
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/

#include "safeMemory/MemoryProtection.h"

#include "safeMemory/MemoryLocations.h"
#include "safeMemory/mpu.h"

#include <interrupts/SuspendResumeAllInterruptsScopedLock.h>

namespace safety
{
namespace
{
constexpr mpu::AccessPermission REGION_FULL_ACCESS = mpu::AccessPermission::FULL_ACCESS;
constexpr mpu::AccessPermission REGION_LOCKED      = mpu::AccessPermission::READ_ONLY;

constexpr uint8_t NUMBER_OF_CONFIGURED_REGIONS = 2U;

struct RegionConfiguration
{
    uint32_t baseAddressRegister;
    uint32_t attributeRegister;
};

/**
 * Expected content of the configured regions, compared against the hardware
 * by the cyclic check. Lives in the protected RAM itself (zero initialized,
 * the linker script asserts that the safety libraries have no preinitialized
 * data) and is written by init() before the MPU is enabled.
 */
RegionConfiguration regionConfiguration[NUMBER_OF_CONFIGURED_REGIONS];

constexpr uint32_t regionAttributes(uint32_t const sizeInBytes, mpu::AccessPermission const access)
{
    // Same memory attributes as the default memory map of the system SRAM, so
    // enabling the MPU does not change the cache behaviour of the regions. No
    // code is executed from RAM.
    return mpu::attributeRegister(
        true, access, mpu::NORMAL_WRITE_BACK_WRITE_ALLOCATE, 0U, sizeInBytes);
}

void setRegionAccess(uint8_t const region, mpu::AccessPermission const access)
{
    // RNR is global state and the hooks of wrapped ISRs change it
    ::interrupts::SuspendResumeAllInterruptsScopedLock const lock;
    mpu::setAccessPermission(region, access);
}
} // namespace

void MemoryProtection::init()
{
    mpu::globalDisable();

    regionConfiguration[FUSA_REGION]
        = {mpu::baseAddressRegister(memory_locations::protectedRamStart(), FUSA_REGION),
           regionAttributes(memory_locations::protectedRamSize(), REGION_LOCKED)};
    regionConfiguration[SAFETY_STACK_REGION]
        = {mpu::baseAddressRegister(memory_locations::safetyStackStart(), SAFETY_STACK_REGION),
           regionAttributes(memory_locations::safetyStackSize(), REGION_FULL_ACCESS)};

    for (uint8_t region = 0U; region < NUMBER_OF_CONFIGURED_REGIONS; ++region)
    {
        mpu::setRegion(
            region,
            regionConfiguration[region].baseAddressRegister,
            regionConfiguration[region].attributeRegister);
    }
    uint8_t const regionCount = mpu::regionCount();
    for (uint8_t region = NUMBER_OF_CONFIGURED_REGIONS; region < regionCount; ++region)
    {
        mpu::clearRegion(region);
    }

    mpu::enableMemManageFault();
    mpu::globalEnable();
}

void MemoryProtection::fusaGateOpen() { setRegionAccess(FUSA_REGION, REGION_FULL_ACCESS); }

void MemoryProtection::fusaGateClose() { setRegionAccess(FUSA_REGION, REGION_LOCKED); }

bool MemoryProtection::fusaGateGetLockAndUnlock()
{
    // the lock is needed here (although it's also done before calling this function)
    // otherwise compiler will break the code when optimizing assembler and C++ code
    ::interrupts::SuspendResumeAllInterruptsScopedLock const lock;
    bool const gateLocked = fusaGateIsLocked();
    mpu::setAccessPermission(FUSA_REGION, REGION_FULL_ACCESS);
    return gateLocked;
}

void MemoryProtection::fusaGateRestoreLock(bool const gateLocked)
{
    setRegionAccess(FUSA_REGION, gateLocked ? REGION_LOCKED : REGION_FULL_ACCESS);
}

bool MemoryProtection::fusaGateIsLocked()
{
    ::interrupts::SuspendResumeAllInterruptsScopedLock const lock;
    return mpu::getAccessPermission(FUSA_REGION) == REGION_LOCKED;
}

void MemoryProtection::fusaTaskStackCloseIsr()
{
    setRegionAccess(SAFETY_STACK_REGION, REGION_LOCKED);
}

void MemoryProtection::fusaTaskStackOpenIsr()
{
    setRegionAccess(SAFETY_STACK_REGION, REGION_FULL_ACCESS);
}

bool MemoryProtection::areRegionsConfiguredCorrectly(uint8_t& failed_region)
{
    ::interrupts::SuspendResumeAllInterruptsScopedLock const lock;

    for (uint8_t region = 0U; region < NUMBER_OF_CONFIGURED_REGIONS; ++region)
    {
        uint32_t expectedAttributes = regionConfiguration[region].attributeRegister;
        if (region == FUSA_REGION)
        {
            // always checked in open state: the cyclic check runs inside the scoped unlock
            expectedAttributes = mpu::withAccessPermission(expectedAttributes, REGION_FULL_ACCESS);
        }
        uint32_t const expectedBaseAddress
            = mpu::baseAddressRegisterReadback(regionConfiguration[region].baseAddressRegister);

        // A base address that is not a multiple of the region size is not
        // honoured by the MPU (the low address bits are ignored), so the
        // configuration itself is checked besides the hardware read back.
        if (!mpu::isAligned(
                regionConfiguration[region].baseAddressRegister,
                regionConfiguration[region].attributeRegister))
        {
            failed_region = region;
            return false;
        }
        if ((mpu::getBaseAddressRegister(region) != expectedBaseAddress)
            || (mpu::getAttributeRegister(region) != expectedAttributes))
        {
            failed_region = region;
            return false;
        }
    }

    uint8_t const regionCount = mpu::regionCount();
    for (uint8_t region = NUMBER_OF_CONFIGURED_REGIONS; region < regionCount; ++region)
    {
        if ((mpu::getAttributeRegister(region) & MPU_RASR_ENABLE_Msk) != 0U)
        {
            failed_region = region;
            return false;
        }
    }

    if (!mpu::isMemManageFaultEnabled())
    {
        failed_region = MEMMANAGE_FAULT_CHECK;
        return false;
    }
    return true;
}
} // namespace safety
