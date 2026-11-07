/********************************************************************************
 * Copyright (c) 2026 Accenture
 *
 * This program and the accompanying materials are made available under the
 * terms of the Apache License Version 2.0 which is available at
 * https://www.apache.org/licenses/LICENSE-2.0
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/

// Tests MemoryProtection against the fake MPU register block of
// test/include/mcu/mcu.h. The region addresses come from the fake
// memory_locations below instead of the linker symbols.

#include <interrupts/SuspendResumeAllInterruptsScopedLock.h>
#include <mcu/mcu.h>
#include <safeMemory/MemoryProtection.cpp>
#include <safeMemory/MemoryProtection.h>

#include <gtest/gtest.h>

namespace fake
{
Probes probes;
MpuRegisters mpu;
ScbRegisters scb;
} // namespace fake

namespace interrupts
{
uint32_t SuspendResumeAllInterruptsScopedLock::acquisitions = 0U;
uint32_t SuspendResumeAllInterruptsScopedLock::depth        = 0U;
} // namespace interrupts

namespace
{
constexpr uint32_t PROTECTED_RAM_START = 0x20400800U;
constexpr uint32_t SAFETY_STACK_START  = 0x20401000U;
constexpr uint32_t REGION_SIZE         = 2048U;

// the fake memory locations, changed by single tests
uint32_t protectedRamStart = PROTECTED_RAM_START;
uint32_t protectedRamSize  = REGION_SIZE;
uint32_t safetyStackStart  = SAFETY_STACK_START;
uint32_t safetyStackSize   = REGION_SIZE;
} // namespace

namespace safety
{
namespace memory_locations
{
uint32_t protectedRamStart() { return ::protectedRamStart; }

uint32_t protectedRamSize() { return ::protectedRamSize; }

uint32_t safetyStackStart() { return ::safetyStackStart; }

uint32_t safetyStackSize() { return ::safetyStackSize; }
} // namespace memory_locations
} // namespace safety

// region size encoding: 2^(SIZE + 1) bytes, rounded up to cover the request
static_assert(::safety::mpu::sizeField(32U) == 4U, "smallest region");
static_assert(::safety::mpu::sizeField(1U) == 4U, "smaller than the smallest region");
static_assert(::safety::mpu::sizeField(2047U) == 10U, "rounded up to 2 KB");
static_assert(::safety::mpu::sizeField(2048U) == 10U, "2 KB");
static_assert(::safety::mpu::sizeField(2049U) == 11U, "rounded up to 4 KB");
static_assert(::safety::mpu::sizeField(0x80000000U) == 30U, "2 GB");
static_assert(::safety::mpu::sizeField(0xFFFFFFFFU) == 31U, "4 GB");
static_assert(::safety::mpu::regionSize(0x160B0015U) == 2048U, "size decoded from RASR");
static_assert(::safety::mpu::isAligned(0x20400800U, 0x160B0015U), "aligned base");
static_assert(!::safety::mpu::isAligned(0x20400400U, 0x160B0015U), "misaligned base");

namespace
{
using ::interrupts::SuspendResumeAllInterruptsScopedLock;
using ::safety::MemoryProtection;

constexpr uint32_t FUSA_REGION         = MemoryProtection::FUSA_REGION;
constexpr uint32_t SAFETY_STACK_REGION = MemoryProtection::SAFETY_STACK_REGION;

// RASR: XN, TEX = 1, C, B (normal memory, write back write allocate), 2 KB, enabled
constexpr uint32_t RASR_READ_ONLY    = 0x160B0015U;
constexpr uint32_t RASR_FULL_ACCESS  = 0x130B0015U;
constexpr uint32_t RASR_AP_MASK      = 0x07000000U;
constexpr uint32_t RASR_ENABLE       = 0x00000001U;
constexpr uint32_t CTRL_ENABLED      = 0x00000005U; // ENABLE and PRIVDEFENA
constexpr uint32_t SHCSR_MEMFAULTENA = 0x00010000U;

uint32_t lockDepth() { return SuspendResumeAllInterruptsScopedLock::depth; }

uint32_t rbar(uint32_t const region) { return fake::mpu.RBAR.value[region]; }

uint32_t rasr(uint32_t const region) { return fake::mpu.RASR.value[region]; }

void setRasr(uint32_t const region, uint32_t const value) { fake::mpu.RASR.value[region] = value; }

class MemoryProtectionTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        fake::mpu.reset();
        fake::scb.SHCSR                                    = 0U;
        fake::probes                                       = fake::Probes{};
        SuspendResumeAllInterruptsScopedLock::acquisitions = 0U;
        SuspendResumeAllInterruptsScopedLock::depth        = 0U;
        protectedRamStart                                  = PROTECTED_RAM_START;
        protectedRamSize                                   = REGION_SIZE;
        safetyStackStart                                   = SAFETY_STACK_START;
        safetyStackSize                                    = REGION_SIZE;
    }

    // init() runs before any ISR exists and does not need the lock; the
    // probe is armed afterwards for the runtime operations
    void armLockProbe()
    {
        fake::probes.lockDepth               = &lockDepth;
        fake::probes.regionAccessOutsideLock = false;
    }

    void initAndOpenGateLikeCyclic()
    {
        MemoryProtection::init();
        MemoryProtection::fusaGateOpen();
    }
};

TEST_F(MemoryProtectionTest, InitProgramsTheProtectedRamRegionReadOnly)
{
    MemoryProtection::init();

    EXPECT_EQ(PROTECTED_RAM_START | FUSA_REGION, rbar(FUSA_REGION));
    EXPECT_EQ(RASR_READ_ONLY, rasr(FUSA_REGION));
    EXPECT_TRUE(MemoryProtection::fusaGateIsLocked());
}

TEST_F(MemoryProtectionTest, InitProgramsTheSafetyStackRegionWithFullAccess)
{
    MemoryProtection::init();

    EXPECT_EQ(SAFETY_STACK_START | SAFETY_STACK_REGION, rbar(SAFETY_STACK_REGION));
    EXPECT_EQ(RASR_FULL_ACCESS, rasr(SAFETY_STACK_REGION));
}

TEST_F(MemoryProtectionTest, InitClearsTheRemainingRegions)
{
    for (uint32_t region = 2U; region < fake::MpuRegisters::NUMBER_OF_REGIONS; ++region)
    {
        setRasr(region, 0xFFFFFFFFU);
        fake::mpu.RBAR.value[region] = 0xFFFFFFE0U;
    }

    MemoryProtection::init();

    for (uint32_t region = 2U; region < fake::MpuRegisters::NUMBER_OF_REGIONS; ++region)
    {
        EXPECT_EQ(0U, rasr(region)) << "region " << region;
    }
}

TEST_F(MemoryProtectionTest, InitEnablesTheMpuWithTheDefaultMemoryMapAndTheMemManageFault)
{
    fake::mpu.CTRL = 0x7U; // HFNMIENA must not survive init

    MemoryProtection::init();

    EXPECT_EQ(CTRL_ENABLED, fake::mpu.CTRL);
    EXPECT_EQ(SHCSR_MEMFAULTENA, fake::scb.SHCSR & SHCSR_MEMFAULTENA);
}

TEST_F(MemoryProtectionTest, InitRoundsTheRegionSizeUpToAPowerOfTwo)
{
    protectedRamSize = 1500U; // -> 2 KB region, SIZE = 10
    safetyStackSize  = 2049U; // -> 4 KB region, SIZE = 11

    MemoryProtection::init();

    EXPECT_EQ(10U << 1U, rasr(FUSA_REGION) & 0x3EU);
    EXPECT_EQ(11U << 1U, rasr(SAFETY_STACK_REGION) & 0x3EU);
}

TEST_F(MemoryProtectionTest, InitProgramsTheRegionsWithTheMpuDisabled)
{
    fake::mpu.CTRL = 0x5U; // enabled from a previous run

    MemoryProtection::init();

    EXPECT_FALSE(fake::probes.regionWriteWhileEnabled);
    EXPECT_EQ(CTRL_ENABLED, fake::mpu.CTRL);
}

TEST_F(MemoryProtectionTest, GateOpenAndCloseChangeOnlyTheAccessPermission)
{
    MemoryProtection::init();

    MemoryProtection::fusaGateOpen();
    EXPECT_EQ(RASR_FULL_ACCESS, rasr(FUSA_REGION));
    EXPECT_FALSE(MemoryProtection::fusaGateIsLocked());

    MemoryProtection::fusaGateClose();
    EXPECT_EQ(RASR_READ_ONLY, rasr(FUSA_REGION));
    EXPECT_TRUE(MemoryProtection::fusaGateIsLocked());

    // the safety stack region is untouched by the gate
    EXPECT_EQ(RASR_FULL_ACCESS, rasr(SAFETY_STACK_REGION));
}

TEST_F(MemoryProtectionTest, GetLockAndUnlockReturnsThePreviousStateAndOpensTheGate)
{
    MemoryProtection::init();

    EXPECT_TRUE(MemoryProtection::fusaGateGetLockAndUnlock());
    EXPECT_EQ(RASR_FULL_ACCESS, rasr(FUSA_REGION));

    EXPECT_FALSE(MemoryProtection::fusaGateGetLockAndUnlock());
    EXPECT_EQ(RASR_FULL_ACCESS, rasr(FUSA_REGION));
}

TEST_F(MemoryProtectionTest, RestoreLockAppliesTheGivenState)
{
    MemoryProtection::init();
    MemoryProtection::fusaGateOpen();

    MemoryProtection::fusaGateRestoreLock(true);
    EXPECT_EQ(RASR_READ_ONLY, rasr(FUSA_REGION));

    MemoryProtection::fusaGateRestoreLock(false);
    EXPECT_EQ(RASR_FULL_ACCESS, rasr(FUSA_REGION));
}

TEST_F(MemoryProtectionTest, FusaGateIsLockedReadsBackTheHardware)
{
    MemoryProtection::init();

    setRasr(FUSA_REGION, RASR_FULL_ACCESS);
    EXPECT_FALSE(MemoryProtection::fusaGateIsLocked());

    setRasr(FUSA_REGION, RASR_READ_ONLY);
    EXPECT_TRUE(MemoryProtection::fusaGateIsLocked());

    // any other access permission is not "locked"
    setRasr(FUSA_REGION, (RASR_READ_ONLY & ~RASR_AP_MASK) | (1U << 24U));
    EXPECT_FALSE(MemoryProtection::fusaGateIsLocked());
}

TEST_F(MemoryProtectionTest, TaskStackCloseAndOpenIsrToggleTheSafetyStackRegion)
{
    MemoryProtection::init();

    MemoryProtection::fusaTaskStackCloseIsr();
    EXPECT_EQ(RASR_READ_ONLY, rasr(SAFETY_STACK_REGION));
    EXPECT_EQ(RASR_READ_ONLY, rasr(FUSA_REGION));

    MemoryProtection::fusaTaskStackOpenIsr();
    EXPECT_EQ(RASR_FULL_ACCESS, rasr(SAFETY_STACK_REGION));
    EXPECT_EQ(RASR_READ_ONLY, rasr(FUSA_REGION));
}

TEST_F(MemoryProtectionTest, RegionAccessesSelectTheRegionNumberAndRunUnderTheInterruptLock)
{
    MemoryProtection::init();
    fake::mpu.RNR.value = 7U;
    armLockProbe();

    MemoryProtection::fusaGateClose();
    EXPECT_EQ(FUSA_REGION, fake::mpu.RNR.value);
    EXPECT_FALSE(fake::probes.regionAccessOutsideLock);

    MemoryProtection::fusaTaskStackCloseIsr();
    EXPECT_EQ(SAFETY_STACK_REGION, fake::mpu.RNR.value);
    EXPECT_FALSE(fake::probes.regionAccessOutsideLock);

    fake::mpu.RNR.value = 7U;
    (void)MemoryProtection::fusaGateIsLocked();
    EXPECT_EQ(FUSA_REGION, fake::mpu.RNR.value);
    EXPECT_FALSE(fake::probes.regionAccessOutsideLock);

    (void)MemoryProtection::fusaGateGetLockAndUnlock();
    MemoryProtection::fusaGateRestoreLock(true);
    MemoryProtection::fusaGateOpen();
    MemoryProtection::fusaTaskStackOpenIsr();
    uint8_t failedRegion = 0U;
    (void)MemoryProtection::areRegionsConfiguredCorrectly(failedRegion);
    EXPECT_FALSE(fake::probes.regionAccessOutsideLock);

    EXPECT_GE(SuspendResumeAllInterruptsScopedLock::acquisitions, 8U);
    EXPECT_EQ(0U, SuspendResumeAllInterruptsScopedLock::depth);
}

TEST_F(MemoryProtectionTest, TheLockProbeSeesAnUnlockedRegionAccess)
{
    // sanity check of the fake: a bare register access trips the probe
    armLockProbe();
    fake::mpu.RNR = 1U;
    EXPECT_TRUE(fake::probes.regionAccessOutsideLock);
}

TEST_F(MemoryProtectionTest, RegionsAreConfiguredCorrectlyAfterInitWithTheGateOpen)
{
    initAndOpenGateLikeCyclic();

    uint8_t failedRegion = 0xAAU;
    EXPECT_TRUE(MemoryProtection::areRegionsConfiguredCorrectly(failedRegion));
    EXPECT_EQ(0xAAU, failedRegion);
}

TEST_F(MemoryProtectionTest, RegionCheckExpectsTheGateOpen)
{
    // the cyclic check runs inside the scoped unlock, a closed gate is a deviation
    MemoryProtection::init();

    uint8_t failedRegion = 0xAAU;
    EXPECT_FALSE(MemoryProtection::areRegionsConfiguredCorrectly(failedRegion));
    EXPECT_EQ(FUSA_REGION, failedRegion);
}

TEST_F(MemoryProtectionTest, RegionCheckDetectsATamperedProtectedRamRegion)
{
    initAndOpenGateLikeCyclic();
    uint8_t failedRegion = 0xAAU;

    fake::mpu.RBAR.value[FUSA_REGION] = (PROTECTED_RAM_START + REGION_SIZE) | FUSA_REGION;
    EXPECT_FALSE(MemoryProtection::areRegionsConfiguredCorrectly(failedRegion));
    EXPECT_EQ(FUSA_REGION, failedRegion);

    fake::mpu.RBAR.value[FUSA_REGION] = PROTECTED_RAM_START | FUSA_REGION;
    setRasr(FUSA_REGION, RASR_FULL_ACCESS | (11U << 1U)); // 4 KB instead of 2 KB
    EXPECT_FALSE(MemoryProtection::areRegionsConfiguredCorrectly(failedRegion));
    EXPECT_EQ(FUSA_REGION, failedRegion);

    setRasr(FUSA_REGION, RASR_FULL_ACCESS & ~RASR_ENABLE);
    EXPECT_FALSE(MemoryProtection::areRegionsConfiguredCorrectly(failedRegion));
    EXPECT_EQ(FUSA_REGION, failedRegion);
}

TEST_F(MemoryProtectionTest, RegionCheckDetectsATamperedSafetyStackRegion)
{
    initAndOpenGateLikeCyclic();
    uint8_t failedRegion = 0xAAU;

    setRasr(SAFETY_STACK_REGION, RASR_READ_ONLY);
    EXPECT_FALSE(MemoryProtection::areRegionsConfiguredCorrectly(failedRegion));
    EXPECT_EQ(SAFETY_STACK_REGION, failedRegion);

    setRasr(SAFETY_STACK_REGION, RASR_FULL_ACCESS);
    fake::mpu.RBAR.value[SAFETY_STACK_REGION] = SAFETY_STACK_START | FUSA_REGION;
    EXPECT_FALSE(MemoryProtection::areRegionsConfiguredCorrectly(failedRegion));
    EXPECT_EQ(SAFETY_STACK_REGION, failedRegion);
}

TEST_F(MemoryProtectionTest, RegionCheckDetectsAMisalignedRegionBase)
{
    // the hardware ignores the low address bits, so the read back alone
    // would not reveal a base address that is not a multiple of the size
    protectedRamStart = PROTECTED_RAM_START + 0x400U;
    initAndOpenGateLikeCyclic();
    fake::mpu.RBAR.value[FUSA_REGION] = protectedRamStart | FUSA_REGION;

    uint8_t failedRegion = 0xAAU;
    EXPECT_FALSE(MemoryProtection::areRegionsConfiguredCorrectly(failedRegion));
    EXPECT_EQ(FUSA_REGION, failedRegion);
}

TEST_F(MemoryProtectionTest, RegionCheckDetectsAStrayRegion)
{
    initAndOpenGateLikeCyclic();
    uint8_t failedRegion = 0xAAU;

    setRasr(3U, RASR_FULL_ACCESS);
    EXPECT_FALSE(MemoryProtection::areRegionsConfiguredCorrectly(failedRegion));
    EXPECT_EQ(3U, failedRegion);

    setRasr(3U, 0U);
    setRasr(15U, RASR_ENABLE);
    EXPECT_FALSE(MemoryProtection::areRegionsConfiguredCorrectly(failedRegion));
    EXPECT_EQ(15U, failedRegion);

    // a disabled region with stale attributes is no deviation
    setRasr(15U, RASR_FULL_ACCESS & ~RASR_ENABLE);
    EXPECT_TRUE(MemoryProtection::areRegionsConfiguredCorrectly(failedRegion));
}

TEST_F(MemoryProtectionTest, RegionCheckDetectsADisabledMemManageFault)
{
    initAndOpenGateLikeCyclic();
    uint8_t failedRegion = 0xAAU;

    fake::scb.SHCSR = 0U;
    EXPECT_FALSE(MemoryProtection::areRegionsConfiguredCorrectly(failedRegion));
    EXPECT_EQ(MemoryProtection::MEMMANAGE_FAULT_CHECK, failedRegion);
}

TEST_F(MemoryProtectionTest, RegionCheckDoesNotCoverTheControlRegister)
{
    // the enable state is reported separately through mpuEnableMonitor
    initAndOpenGateLikeCyclic();
    uint8_t failedRegion = 0xAAU;

    fake::mpu.CTRL = 0U;
    EXPECT_TRUE(MemoryProtection::areRegionsConfiguredCorrectly(failedRegion));
}

TEST_F(MemoryProtectionTest, IsEnabledRequiresEnableAndPrivdefenaWithoutHfnmiena)
{
    MemoryProtection::init();
    EXPECT_TRUE(::safety::mpu::isGlobalEnabled());

    fake::mpu.CTRL = 0x1U;
    EXPECT_FALSE(::safety::mpu::isGlobalEnabled());

    fake::mpu.CTRL = 0x7U;
    EXPECT_FALSE(::safety::mpu::isGlobalEnabled());

    fake::mpu.CTRL = 0x0U;
    EXPECT_FALSE(::safety::mpu::isGlobalEnabled());
}

} // namespace
