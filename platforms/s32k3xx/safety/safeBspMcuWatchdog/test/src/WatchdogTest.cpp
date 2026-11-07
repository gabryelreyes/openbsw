/********************************************************************************
 * Copyright (c) 2026 Accenture
 *
 * This program and the accompanying materials are made available under the
 * terms of the Apache License Version 2.0 which is available at
 * https://www.apache.org/licenses/LICENSE-2.0
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/

// Tests the SWT watchdog driver against the fake register blocks of test/include/mcu/mcu.h.

#include <interrupts/SuspendResumeAllInterruptsScopedLock.h>
#include <mcu/mcu.h>
#include <watchdog/Watchdog.cpp>
#include <watchdog/Watchdog.h>

#include <gtest/gtest.h>

#include <vector>

namespace fake
{
SwtRegisters swt;
RgmRegisters rgm;
NvicRegisters nvic;
} // namespace fake

namespace interrupts
{
uint32_t SuspendResumeAllInterruptsScopedLock::acquisitions = 0U;
uint32_t SuspendResumeAllInterruptsScopedLock::depth        = 0U;
} // namespace interrupts

namespace
{
using ::safety::bsp::Watchdog;

constexpr uint32_t TIMEOUT_MS    = 250U;
// 32 kHz SIRC: 32 ticks per millisecond
constexpr uint32_t TIMEOUT_TICKS = 8000U;

constexpr uint32_t CR_MAP_BITS    = 0xFF000000U;
constexpr uint32_t CR_RESERVED    = 0x8U;
constexpr uint32_t CR_CONFIG_BITS = SWT_CR_SMD_MASK | SWT_CR_RIA_MASK | SWT_CR_WND_MASK
                                    | SWT_CR_ITR_MASK | SWT_CR_HLK_MASK | SWT_CR_SLK_MASK
                                    | SWT_CR_STP_MASK | SWT_CR_FRZ_MASK | SWT_CR_WEN_MASK;
// fixed service mode, reset on an invalid access, frozen in debug mode, soft locked, enabled
constexpr uint32_t CR_ENABLED
    = SWT_CR_RIA_MASK | SWT_CR_FRZ_MASK | SWT_CR_SLK_MASK | SWT_CR_WEN_MASK;

constexpr uint32_t UNLOCK_KEY_1  = 0xC520U;
constexpr uint32_t UNLOCK_KEY_2  = 0xD928U;
constexpr uint32_t SERVICE_KEY_1 = 0xA602U;
constexpr uint32_t SERVICE_KEY_2 = 0xB480U;

uint32_t lockDepth() { return ::interrupts::SuspendResumeAllInterruptsScopedLock::depth; }

class WatchdogTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        ::fake::swt.reset();
        ::fake::nvic.reset();
        ::fake::rgm.DES.value                                            = 0U;
        ::fake::rgm.FES.value                                            = 0U;
        ::fake::swt.lockDepth                                            = &lockDepth;
        ::interrupts::SuspendResumeAllInterruptsScopedLock::acquisitions = 0U;
        ::interrupts::SuspendResumeAllInterruptsScopedLock::depth        = 0U;
    }

    /** Puts the fake into the state the startup code leaves: watchdog disabled, unlocked. */
    static void disabledByStartup() { ::fake::swt.CR.value &= ~SWT_CR_WEN_MASK; }

    /** Clears the recorded accesses, keeps the register values. */
    static void clearRecords()
    {
        ::fake::swt.serviceWrites.clear();
        ::fake::swt.writesWhileLocked = 0U;
        ::fake::swt.controlWrites     = 0U;
        ::fake::swt.services          = 0U;
        ::fake::swt.invalidAccesses   = 0U;
        ::fake::swt.writesOutsideLock = 0U;
    }
};

TEST_F(WatchdogTest, DefaultTimeoutAndClockMatchTheSirc)
{
    EXPECT_EQ(250U, Watchdog::DEFAULT_TIMEOUT);
    EXPECT_EQ(32000U, Watchdog::DEFAULT_CLOCK_SPEED);
}

TEST_F(WatchdogTest, EnableProgramsTimeoutAndControlWithInterrupt)
{
    disabledByStartup();

    Watchdog::enableWatchdog(TIMEOUT_MS, true);

    EXPECT_EQ(TIMEOUT_TICKS, static_cast<uint32_t>(::fake::swt.TO));
    uint32_t const cr = ::fake::swt.CR;
    EXPECT_EQ(CR_ENABLED | SWT_CR_ITR_MASK, cr & CR_CONFIG_BITS);
    // the initiator access bits and the reserved bit are kept
    EXPECT_EQ(CR_MAP_BITS | CR_RESERVED, cr & ~CR_CONFIG_BITS);
    EXPECT_TRUE(::fake::nvic.isEnabled(SWT0_IRQn));
    EXPECT_EQ(0U, ::fake::swt.writesWhileLocked);
    EXPECT_EQ(0U, ::fake::swt.invalidAccesses);
    EXPECT_EQ(0U, ::fake::swt.writesOutsideLock);
}

TEST_F(WatchdogTest, EnableWithoutInterruptResetsOnTheFirstTimeout)
{
    disabledByStartup();
    ::fake::nvic.ISER[SWT0_IRQn >> 5U] = 1U << (SWT0_IRQn & 0x1FU);

    Watchdog::enableWatchdog(TIMEOUT_MS, false);

    EXPECT_EQ(CR_ENABLED, ::fake::swt.CR & CR_CONFIG_BITS);
    EXPECT_FALSE(::fake::nvic.isEnabled(SWT0_IRQn));
}

TEST_F(WatchdogTest, EnableUsesTheGivenClockSpeed)
{
    disabledByStartup();

    Watchdog::enableWatchdog(100U, false, 128000U);

    EXPECT_EQ(12800U, static_cast<uint32_t>(::fake::swt.TO));
}

TEST_F(WatchdogTest, EnableReloadsTheCounterWithTheFixedServiceSequence)
{
    disabledByStartup();

    Watchdog::enableWatchdog(TIMEOUT_MS, true);

    ASSERT_GE(::fake::swt.serviceWrites.size(), 2U);
    std::vector<uint32_t> const lastTwo(
        ::fake::swt.serviceWrites.end() - 2, ::fake::swt.serviceWrites.end());
    EXPECT_EQ((std::vector<uint32_t>{SERVICE_KEY_1, SERVICE_KEY_2}), lastTwo);
    EXPECT_EQ(1U, ::fake::swt.services);
}

TEST_F(WatchdogTest, EnableDoesNotCountAsService)
{
    disabledByStartup();
    uint32_t const before = Watchdog::getWatchdogServiceCounter();

    Watchdog::enableWatchdog(TIMEOUT_MS, true);

    EXPECT_EQ(before, Watchdog::getWatchdogServiceCounter());
}

TEST_F(WatchdogTest, EnableClearsAPendingTimeoutFlag)
{
    // the boot ROM may leave the timeout flag set
    disabledByStartup();
    ::fake::swt.IR.value                  = SWT_IR_TIF_MASK;
    ::fake::nvic.pending[SWT0_IRQn >> 5U] = 1U << (SWT0_IRQn & 0x1FU);

    Watchdog::enableWatchdog(TIMEOUT_MS, true);

    EXPECT_EQ(0U, ::fake::swt.IR & SWT_IR_TIF_MASK);
    EXPECT_FALSE(::fake::nvic.isPending(SWT0_IRQn));
}

TEST_F(WatchdogTest, EnableUnlocksASoftLockedWatchdogFirst)
{
    disabledByStartup();
    Watchdog::enableWatchdog(TIMEOUT_MS, true);
    clearRecords();

    Watchdog::enableWatchdog(500U, false);

    ASSERT_GE(::fake::swt.serviceWrites.size(), 2U);
    EXPECT_EQ(UNLOCK_KEY_1, ::fake::swt.serviceWrites[0]);
    EXPECT_EQ(UNLOCK_KEY_2, ::fake::swt.serviceWrites[1]);
    EXPECT_EQ(0U, ::fake::swt.writesWhileLocked);
    EXPECT_EQ(16000U, static_cast<uint32_t>(::fake::swt.TO));
    EXPECT_EQ(CR_ENABLED, ::fake::swt.CR & CR_CONFIG_BITS);
    EXPECT_EQ(0U, ::fake::swt.invalidAccesses);
}

TEST_F(WatchdogTest, EnableDisablesTheWatchdogWhileReconfiguring)
{
    disabledByStartup();
    Watchdog::enableWatchdog(TIMEOUT_MS, true);
    clearRecords();

    Watchdog::enableWatchdog(TIMEOUT_MS, true);

    // one write clearing WEN before the timeout is changed, one write enabling it again
    EXPECT_EQ(2U, ::fake::swt.controlWrites);
}

TEST_F(WatchdogTest, EnableDoesNotSetTheHardLock)
{
    disabledByStartup();

    Watchdog::enableWatchdog(TIMEOUT_MS, true);

    EXPECT_EQ(0U, ::fake::swt.CR & SWT_CR_HLK_MASK);
}

TEST_F(WatchdogTest, DisableUnlocksAndClearsTheEnable)
{
    disabledByStartup();
    Watchdog::enableWatchdog(TIMEOUT_MS, true);
    clearRecords();

    Watchdog::disableWatchdog();

    EXPECT_FALSE(::fake::swt.isEnabled());
    EXPECT_EQ(0U, ::fake::swt.writesWhileLocked);
    EXPECT_EQ((std::vector<uint32_t>{UNLOCK_KEY_1, UNLOCK_KEY_2}), ::fake::swt.serviceWrites);
    EXPECT_FALSE(::fake::nvic.isEnabled(SWT0_IRQn));
    EXPECT_EQ(0U, ::fake::swt.writesOutsideLock);
    EXPECT_EQ(0U, ::fake::swt.invalidAccesses);
}

TEST_F(WatchdogTest, DisableOfAnUnlockedWatchdogWritesNoKeys)
{
    // enabled by the boot ROM, not locked
    ::fake::swt.CR.value |= SWT_CR_WEN_MASK;

    Watchdog::disableWatchdog();

    EXPECT_FALSE(::fake::swt.isEnabled());
    EXPECT_TRUE(::fake::swt.serviceWrites.empty());
}

TEST_F(WatchdogTest, DisableClearsAPendingTimeout)
{
    disabledByStartup();
    Watchdog::enableWatchdog(TIMEOUT_MS, true);
    ::fake::swt.IR.value                  = SWT_IR_TIF_MASK;
    ::fake::nvic.pending[SWT0_IRQn >> 5U] = 1U << (SWT0_IRQn & 0x1FU);

    Watchdog::disableWatchdog();

    EXPECT_EQ(0U, ::fake::swt.IR & SWT_IR_TIF_MASK);
    EXPECT_FALSE(::fake::nvic.isPending(SWT0_IRQn));
}

TEST_F(WatchdogTest, DefaultConstructorDisablesTheWatchdog)
{
    ::fake::swt.CR.value |= SWT_CR_WEN_MASK;

    Watchdog const watchdog;
    (void)watchdog;

    EXPECT_FALSE(::fake::swt.isEnabled());
}

TEST_F(WatchdogTest, TimeoutConstructorEnablesTheWatchdogWithoutInterrupt)
{
    disabledByStartup();

    Watchdog const watchdog(TIMEOUT_MS);
    (void)watchdog;

    EXPECT_EQ(TIMEOUT_TICKS, static_cast<uint32_t>(::fake::swt.TO));
    EXPECT_EQ(CR_ENABLED, ::fake::swt.CR & CR_CONFIG_BITS);
}

TEST_F(WatchdogTest, ServiceWritesTheFixedSequenceAndCounts)
{
    disabledByStartup();
    Watchdog::enableWatchdog(TIMEOUT_MS, true);
    clearRecords();
    uint32_t const before = Watchdog::getWatchdogServiceCounter();

    Watchdog::serviceWatchdog();
    Watchdog::serviceWatchdog();

    EXPECT_EQ(before + 2U, Watchdog::getWatchdogServiceCounter());
    EXPECT_EQ(
        (std::vector<uint32_t>{SERVICE_KEY_1, SERVICE_KEY_2, SERVICE_KEY_1, SERVICE_KEY_2}),
        ::fake::swt.serviceWrites);
    EXPECT_EQ(2U, ::fake::swt.services);
    EXPECT_EQ(0U, ::fake::swt.invalidAccesses);
    EXPECT_EQ(0U, ::fake::swt.writesOutsideLock);
    // servicing keeps the soft lock
    EXPECT_NE(0U, ::fake::swt.CR & SWT_CR_SLK_MASK);
}

TEST_F(WatchdogTest, ConfigurationIsValidAfterEnable)
{
    disabledByStartup();

    Watchdog::enableWatchdog(TIMEOUT_MS, true);
    EXPECT_TRUE(Watchdog::checkWatchdogConfiguration(TIMEOUT_MS));

    Watchdog::enableWatchdog(TIMEOUT_MS, false);
    EXPECT_TRUE(Watchdog::checkWatchdogConfiguration(TIMEOUT_MS));
}

TEST_F(WatchdogTest, ConfigurationIsValidAfterService)
{
    disabledByStartup();
    Watchdog::enableWatchdog(TIMEOUT_MS, true);

    Watchdog::serviceWatchdog();

    EXPECT_TRUE(Watchdog::checkWatchdogConfiguration(TIMEOUT_MS));
}

TEST_F(WatchdogTest, ConfigurationIsInvalidForAnotherTimeout)
{
    disabledByStartup();
    Watchdog::enableWatchdog(TIMEOUT_MS, true);

    EXPECT_FALSE(Watchdog::checkWatchdogConfiguration(500U));
    EXPECT_FALSE(Watchdog::checkWatchdogConfiguration(TIMEOUT_MS, 128000U));
}

TEST_F(WatchdogTest, ConfigurationIsInvalidWhenDisabled)
{
    disabledByStartup();

    EXPECT_FALSE(Watchdog::checkWatchdogConfiguration(TIMEOUT_MS));

    Watchdog::enableWatchdog(TIMEOUT_MS, true);
    Watchdog::disableWatchdog();

    EXPECT_FALSE(Watchdog::checkWatchdogConfiguration(TIMEOUT_MS));
}

TEST_F(WatchdogTest, ConfigurationIsInvalidAfterTampering)
{
    struct Tamper
    {
        char const* name;
        void (*apply)();
    };

    Tamper const tampers[] = {
        {"timeout", []() { ::fake::swt.TO.value = TIMEOUT_TICKS + 1U; }},
        {"enable", []() { ::fake::swt.CR.value &= ~SWT_CR_WEN_MASK; }},
        {"soft lock", []() { ::fake::swt.CR.value &= ~SWT_CR_SLK_MASK; }},
        {"hard lock", []() { ::fake::swt.CR.value |= SWT_CR_HLK_MASK; }},
        {"window mode", []() { ::fake::swt.CR.value |= SWT_CR_WND_MASK; }},
        {"keyed service", []() { ::fake::swt.CR.value |= (1U << 9U); }},
        {"reset on invalid access", []() { ::fake::swt.CR.value &= ~SWT_CR_RIA_MASK; }},
        {"debug freeze", []() { ::fake::swt.CR.value &= ~SWT_CR_FRZ_MASK; }},
        {"stop mode", []() { ::fake::swt.CR.value |= SWT_CR_STP_MASK; }},
        {"interrupt line",
         []() { ::fake::nvic.ICER[SWT0_IRQn >> 5U] = 1U << (SWT0_IRQn & 0x1FU); }},
    };

    for (auto const& tamper : tampers)
    {
        SetUp();
        disabledByStartup();
        Watchdog::enableWatchdog(TIMEOUT_MS, true);
        ASSERT_TRUE(Watchdog::checkWatchdogConfiguration(TIMEOUT_MS)) << tamper.name;

        tamper.apply();

        EXPECT_FALSE(Watchdog::checkWatchdogConfiguration(TIMEOUT_MS)) << tamper.name;
    }
}

TEST_F(WatchdogTest, ConfigurationCheckIgnoresTheInitiatorAccessBits)
{
    disabledByStartup();
    Watchdog::enableWatchdog(TIMEOUT_MS, true);

    ::fake::swt.CR.value &= ~CR_MAP_BITS;

    EXPECT_TRUE(Watchdog::checkWatchdogConfiguration(TIMEOUT_MS));
}

TEST_F(WatchdogTest, InterruptLineWithoutInterruptModeIsValid)
{
    disabledByStartup();
    Watchdog::enableWatchdog(TIMEOUT_MS, false);

    ::fake::nvic.ISER[SWT0_IRQn >> 5U] = 1U << (SWT0_IRQn & 0x1FU);

    EXPECT_TRUE(Watchdog::checkWatchdogConfiguration(TIMEOUT_MS));
}

TEST_F(WatchdogTest, ResetFromWatchdogReadsTheSwt0ResetFlag)
{
    EXPECT_FALSE(Watchdog::isResetFromWatchdog());

    // another functional reset source (external reset) does not count
    ::fake::rgm.FES.value = 0x1U;
    EXPECT_FALSE(Watchdog::isResetFromWatchdog());

    ::fake::rgm.FES.value |= MC_RGM_FES_SWT0_RST_MASK;
    EXPECT_TRUE(Watchdog::isResetFromWatchdog());
}

TEST_F(WatchdogTest, ClearResetFlagClearsOnlyTheSwt0Flag)
{
    ::fake::rgm.FES.value = 0x1U | MC_RGM_FES_SWT0_RST_MASK;
    ::fake::rgm.DES.value = 0x1U;

    Watchdog::clearResetFlag();

    EXPECT_FALSE(Watchdog::isResetFromWatchdog());
    EXPECT_EQ(0x1U, static_cast<uint32_t>(::fake::rgm.FES));
    EXPECT_EQ(0x1U, static_cast<uint32_t>(::fake::rgm.DES));
}

TEST_F(WatchdogTest, ResetFlagFunctionsDoNotTouchTheWatchdog)
{
    disabledByStartup();
    Watchdog::enableWatchdog(TIMEOUT_MS, true);
    clearRecords();

    (void)Watchdog::isResetFromWatchdog();
    Watchdog::clearResetFlag();

    EXPECT_TRUE(::fake::swt.serviceWrites.empty());
    EXPECT_EQ(0U, ::fake::swt.controlWrites);
}

} // namespace
