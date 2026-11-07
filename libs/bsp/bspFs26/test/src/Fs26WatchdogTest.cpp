/********************************************************************************
 * Copyright (c) 2026 Accenture
 *
 * This program and the accompanying materials are made available under the
 * terms of the Apache License Version 2.0 which is available at
 * https://www.apache.org/licenses/LICENSE-2.0
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/

#include "fs26/Fs26Watchdog.h"
#include "FakeSpi.h"
#include "fs26/Frame.h"
#include "fs26/Fs26Registers.h"

#include <gtest/gtest.h>

namespace
{
using namespace ::fs26;

using State      = Fs26Watchdog::State;
using FailReason = Fs26Watchdog::FailReason;

// A configuration like the one of the S32K344 EVB: no OV/UV reactions, no
// FCCU monitoring, default watchdog limits, 16 ms window with 37.5 % closed.
Fs26Watchdog::InitConfig const INIT_CONFIG = {{
    {reg::FS_I_OVUV_SAFE_REACTION1, 0x0000U, 0xFFFFU, 0xFFFFU},
    {reg::FS_I_OVUV_SAFE_REACTION2, 0x0000U, 0xFFFFU, 0xFFFFU},
    {reg::FS_I_SAFE_INPUTS, 0x0080U, 0xFFFFU, 0xFF7FU},
    {reg::FS_I_FSSM, 0x50C0U, 0xAF3FU, fssm::CONFIG_MASK},
    {reg::FS_I_WD_CFG, 0x4200U, 0xBDFFU, wdCfg::CONFIG_MASK},
    {reg::FS_WDW_DURATION, 0x804BU, 0x7FB4U, 0xFFFFU},
}};

Fs26Watchdog::Config const CONFIG = {false, true, 7U, 3U, 10U};

struct Fs26WatchdogTest : ::testing::Test
{
    FakeSpi spi;
    Fs26Watchdog watchdog{spi};

    size_t countWrites(uint8_t const address) const
    {
        size_t count = 0U;
        for (Request const& r : spi.requests)
        {
            if (r.write && (r.address == address))
            {
                ++count;
            }
        }
        return count;
    }

    uint16_t lastAnswer() const
    {
        for (size_t i = spi.requests.size(); i > 0U; --i)
        {
            Request const& r = spi.requests[i - 1U];
            if (r.write && (r.address == reg::FS_WD_ANSWER))
            {
                return r.data;
            }
        }
        return 0U;
    }

    void refreshTimes(uint32_t const times)
    {
        for (uint32_t i = 0U; i < times; ++i)
        {
            ASSERT_TRUE(watchdog.refresh());
        }
    }
};

TEST_F(Fs26WatchdogTest, initFromInitFsConfiguresTheDeviceAndClosesTheWindow)
{
    ASSERT_TRUE(watchdog.init(INIT_CONFIG, CONFIG));
    EXPECT_EQ(State::NORMAL, watchdog.getState());
    EXPECT_TRUE(watchdog.getDiagnostics().initFsSeen);
    EXPECT_FALSE(watchdog.getDiagnostics().debugMode);
    EXPECT_FALSE(watchdog.getDiagnostics().configMismatch);
    EXPECT_EQ(FakeSpi::CHALLENGER_DEVICE_ID, watchdog.getDiagnostics().deviceId);
    EXPECT_EQ(fsStates::INIT_FS, watchdog.getDiagnostics().fsStatesAtInit);

    // Every INIT register and its twin were written, each followed by the twin.
    for (Fs26Watchdog::InitRegister const& r : INIT_CONFIG.registers)
    {
        EXPECT_EQ(r.value, spi.regs[r.address]);
        EXPECT_EQ(r.notValue, spi.regs[r.address + 1U]);
    }
    EXPECT_FALSE(spi.regCorrupt);
    EXPECT_EQ(1U, spi.goodRefreshes);
    EXPECT_EQ(0U, spi.badRefreshes);
    EXPECT_EQ(fsStates::SAFETY_OUTPUTS_NOT_RELEASED, spi.fsState);
    EXPECT_EQ(1U, watchdog.getDiagnostics().refreshes);
}

TEST_F(Fs26WatchdogTest, initWriteOrderIsRegisterThenTwin)
{
    ASSERT_TRUE(watchdog.init(INIT_CONFIG, CONFIG));
    // requests: id, states, then per register: write, write twin, read, read twin
    size_t index = 2U;
    for (Fs26Watchdog::InitRegister const& r : INIT_CONFIG.registers)
    {
        ASSERT_LT(index + 3U, spi.requests.size());
        EXPECT_TRUE(spi.requests[index].write);
        EXPECT_EQ(r.address, spi.requests[index].address);
        EXPECT_TRUE(spi.requests[index + 1U].write);
        EXPECT_EQ(r.address + 1U, spi.requests[index + 1U].address);
        EXPECT_FALSE(spi.requests[index + 2U].write);
        EXPECT_FALSE(spi.requests[index + 3U].write);
        index += 4U;
    }
    // then the first refresh: token read, answer write
    EXPECT_EQ(reg::FS_WD_TOKEN, spi.requests[index].address);
    EXPECT_FALSE(spi.requests[index].write);
    EXPECT_EQ(reg::FS_WD_ANSWER, spi.requests[index + 1U].address);
    EXPECT_TRUE(spi.requests[index + 1U].write);
    EXPECT_EQ(challengerAnswer(FakeSpi::DEFAULT_TOKEN), spi.requests[index + 1U].data);
}

TEST_F(Fs26WatchdogTest, initFromNormalVerifiesTheLockedConfiguration)
{
    // First boot configures the device, the MCU-only reset finds it running.
    ASSERT_TRUE(watchdog.init(INIT_CONFIG, CONFIG));
    spi.requests.clear();

    Fs26Watchdog second(spi);
    ASSERT_TRUE(second.init(INIT_CONFIG, CONFIG));
    EXPECT_EQ(State::NORMAL, second.getState());
    EXPECT_FALSE(second.getDiagnostics().initFsSeen);
    EXPECT_FALSE(second.getDiagnostics().configMismatch);
    EXPECT_EQ(0U, countWrites(reg::FS_I_WD_CFG));
    EXPECT_EQ(1U, countWrites(reg::FS_WD_ANSWER));
    EXPECT_EQ(2U, spi.goodRefreshes);
}

TEST_F(Fs26WatchdogTest, initFromNormalWithMismatchingConfigurationIsDegraded)
{
    ASSERT_TRUE(watchdog.init(INIT_CONFIG, CONFIG));

    Fs26Watchdog::InitConfig other = INIT_CONFIG;
    other.registers[5].value       = 0x904BU; // 24 ms instead of 16 ms
    other.registers[5].notValue    = 0x6FB4U;
    Fs26Watchdog second(spi);
    ASSERT_TRUE(second.init(other, CONFIG));
    EXPECT_EQ(State::DEGRADED, second.getState());
    EXPECT_TRUE(second.getDiagnostics().configMismatch);
    // Still refreshing: the FS26 decides, the MCU only reports.
    EXPECT_TRUE(second.refresh());
    EXPECT_EQ(3U, spi.goodRefreshes);
}

TEST_F(Fs26WatchdogTest, initInDebugModeReportsDebug)
{
    spi.debugMode = true;
    ASSERT_TRUE(watchdog.init(INIT_CONFIG, CONFIG));
    EXPECT_EQ(State::DEBUG, watchdog.getState());
    EXPECT_TRUE(watchdog.getDiagnostics().debugMode);
    EXPECT_TRUE(watchdog.getDiagnostics().initFsSeen);
    EXPECT_NE(0U, watchdog.getDiagnostics().fsStatesAtInit & fsStates::DBG_MODE);
    refreshTimes(30U);
    EXPECT_EQ(31U, spi.goodRefreshes);
    // No release in debug mode (FS0B cannot be released there).
    EXPECT_EQ(0U, spi.releases);
    EXPECT_FALSE(watchdog.getDiagnostics().fs0bReleased);
}

TEST_F(Fs26WatchdogTest, initCanLeaveDebugMode)
{
    spi.debugMode               = true;
    Fs26Watchdog::Config config = CONFIG;
    config.exitDebugMode        = true;
    ASSERT_TRUE(watchdog.init(INIT_CONFIG, config));
    EXPECT_FALSE(spi.debugMode);
    EXPECT_EQ(State::NORMAL, watchdog.getState());
    EXPECT_FALSE(watchdog.getDiagnostics().debugMode);
    EXPECT_NE(0U, watchdog.getDiagnostics().fsStatesAtInit & fsStates::DBG_MODE);
    EXPECT_EQ(0U, watchdog.getDiagnostics().fsStates & fsStates::DBG_MODE);
    // Not in debug mode any more: FS0B gets released like in normal mode.
    refreshTimes(10U);
    EXPECT_TRUE(watchdog.getDiagnostics().fs0bReleased);
}

TEST_F(Fs26WatchdogTest, initRejectsASimpleWatchdogDevice)
{
    spi.setDeviceId(FakeSpi::SIMPLE_DEVICE_ID);
    EXPECT_FALSE(watchdog.init(INIT_CONFIG, CONFIG));
    EXPECT_EQ(State::FAILED, watchdog.getState());
    EXPECT_EQ(FailReason::UNSUPPORTED_DEVICE, watchdog.getDiagnostics().failReason);
    EXPECT_EQ(FakeSpi::SIMPLE_DEVICE_ID, watchdog.getDiagnostics().deviceId);
    EXPECT_FALSE(watchdog.refresh());
    EXPECT_EQ(0U, spi.goodRefreshes + spi.badRefreshes);
    EXPECT_EQ(0U, countWrites(reg::FS_I_WD_CFG));
}

TEST_F(Fs26WatchdogTest, initRejectsAnotherFamily)
{
    spi.setDeviceId(0x0106U); // family 4, device 6
    EXPECT_FALSE(watchdog.init(INIT_CONFIG, CONFIG));
    EXPECT_EQ(FailReason::UNSUPPORTED_DEVICE, watchdog.getDiagnostics().failReason);
}

TEST_F(Fs26WatchdogTest, initWithoutLinkFails)
{
    spi.failTransfersRemaining = 100U;
    EXPECT_FALSE(watchdog.init(INIT_CONFIG, CONFIG));
    EXPECT_EQ(State::FAILED, watchdog.getState());
    EXPECT_EQ(FailReason::SPI_LINK, watchdog.getDiagnostics().failReason);
    EXPECT_FALSE(watchdog.refresh());
}

TEST_F(Fs26WatchdogTest, refreshBeforeInitFails)
{
    EXPECT_EQ(State::UNINIT, watchdog.getState());
    EXPECT_FALSE(watchdog.refresh());
    EXPECT_FALSE(watchdog.prepareReset());
    EXPECT_EQ(0U, spi.transfers);
}

TEST_F(Fs26WatchdogTest, refreshAnswersTheCurrentToken)
{
    ASSERT_TRUE(watchdog.init(INIT_CONFIG, CONFIG));
    for (uint32_t i = 0U; i < 50U; ++i)
    {
        uint16_t const token = spi.token();
        ASSERT_TRUE(watchdog.refresh());
        EXPECT_EQ(challengerAnswer(token), lastAnswer());
        EXPECT_NE(token, spi.token()); // a good refresh advances the token
    }
    EXPECT_EQ(51U, spi.goodRefreshes);
    EXPECT_EQ(0U, spi.badRefreshes);
    EXPECT_EQ(0U, spi.wdErrCnt);
    EXPECT_EQ(51U, watchdog.getDiagnostics().refreshes);
    EXPECT_EQ(0U, watchdog.getDiagnostics().failedRefreshes);
}

TEST_F(Fs26WatchdogTest, tokenReadIsRetriedOnce)
{
    ASSERT_TRUE(watchdog.init(INIT_CONFIG, CONFIG));
    spi.corruptResponsesRemaining = 1U;
    EXPECT_TRUE(watchdog.refresh());
    EXPECT_EQ(1U, watchdog.getDiagnostics().retries);
    EXPECT_EQ(0U, watchdog.getDiagnostics().failedRefreshes);
    EXPECT_EQ(2U, spi.goodRefreshes);

    spi.failTransfersRemaining = 1U;
    EXPECT_TRUE(watchdog.refresh());
    EXPECT_EQ(2U, watchdog.getDiagnostics().retries);
    EXPECT_EQ(3U, spi.goodRefreshes);

    // Two failures in a row on the token read: the refresh fails, no answer sent.
    spi.failTransfersRemaining = 2U;
    EXPECT_FALSE(watchdog.refresh());
    EXPECT_EQ(1U, watchdog.getDiagnostics().failedRefreshes);
    EXPECT_EQ(1U, watchdog.getDiagnostics().consecutiveFailures);
    EXPECT_EQ(3U, spi.goodRefreshes);
    EXPECT_EQ(State::NORMAL, watchdog.getState());

    // A good refresh clears the consecutive counter.
    EXPECT_TRUE(watchdog.refresh());
    EXPECT_EQ(0U, watchdog.getDiagnostics().consecutiveFailures);
}

TEST_F(Fs26WatchdogTest, lostAnswerResponseIsNotRetried)
{
    ASSERT_TRUE(watchdog.init(INIT_CONFIG, CONFIG));
    spi.requests.clear();
    // token read intact, answer response corrupted: the device may have
    // accepted the answer, so it is not repeated
    spi.corruptDelay              = 1U;
    spi.corruptResponsesRemaining = 1U;
    EXPECT_FALSE(watchdog.refresh());
    EXPECT_EQ(1U, countWrites(reg::FS_WD_ANSWER));
    EXPECT_EQ(0U, watchdog.getDiagnostics().retries);
    EXPECT_EQ(1U, watchdog.getDiagnostics().failedRefreshes);
    EXPECT_EQ(2U, spi.goodRefreshes);
    EXPECT_EQ(State::NORMAL, watchdog.getState());
}

TEST_F(Fs26WatchdogTest, threeConsecutiveFailuresEndInFailed)
{
    ASSERT_TRUE(watchdog.init(INIT_CONFIG, CONFIG));
    spi.failTransfersRemaining = 1000U;
    EXPECT_FALSE(watchdog.refresh());
    EXPECT_EQ(State::NORMAL, watchdog.getState());
    EXPECT_FALSE(watchdog.refresh());
    EXPECT_EQ(State::NORMAL, watchdog.getState());
    EXPECT_FALSE(watchdog.refresh());
    EXPECT_EQ(State::FAILED, watchdog.getState());
    EXPECT_EQ(FailReason::REFRESH, watchdog.getDiagnostics().failReason);
    EXPECT_EQ(3U, watchdog.getDiagnostics().failedRefreshes);
    EXPECT_EQ(3U, watchdog.getDiagnostics().consecutiveFailures);

    // FAILED is final: no more traffic even when the link is back.
    spi.failTransfersRemaining = 0U;
    uint32_t const transfers   = spi.transfers;
    EXPECT_FALSE(watchdog.refresh());
    EXPECT_EQ(transfers, spi.transfers);
    EXPECT_FALSE(watchdog.prepareReset());
}

TEST_F(Fs26WatchdogTest, fs0bIsReleasedAfterTheFaultErrorCounterReachesZero)
{
    ASSERT_TRUE(watchdog.init(INIT_CONFIG, CONFIG));
    EXPECT_EQ(1U, spi.fltErrCnt);
    // 7 good refreshes (one at init) bring the fault error counter to 0; the
    // release is attempted at the next check (every 10th refresh).
    refreshTimes(8U);
    EXPECT_EQ(0U, spi.fltErrCnt);
    EXPECT_FALSE(watchdog.getDiagnostics().fs0bReleased);
    EXPECT_EQ(0U, spi.releases);
    refreshTimes(2U);
    EXPECT_EQ(1U, watchdog.getDiagnostics().checks);
    EXPECT_EQ(1U, spi.releases);
    EXPECT_TRUE(spi.fs0bReleased);
    EXPECT_TRUE(watchdog.getDiagnostics().fs0bReleased);
    EXPECT_EQ(fsStates::NORMAL, spi.fsState);
    EXPECT_EQ(0U, watchdog.getDiagnostics().faultErrorCounter);
    // Released once only.
    refreshTimes(20U);
    EXPECT_EQ(1U, spi.releases);
}

TEST_F(Fs26WatchdogTest, fs0bIsNotReleasedWhenDisabled)
{
    Fs26Watchdog::Config config = CONFIG;
    config.releaseFs0b          = false;
    ASSERT_TRUE(watchdog.init(INIT_CONFIG, config));
    refreshTimes(40U);
    EXPECT_EQ(0U, spi.releases);
    EXPECT_FALSE(spi.fs0bReleased);
    EXPECT_EQ(fsStates::SAFETY_OUTPUTS_NOT_RELEASED, spi.fsState);
}

TEST_F(Fs26WatchdogTest, fs0bIsNotReleasedWhileTheFaultErrorCounterIsSet)
{
    ASSERT_TRUE(watchdog.init(INIT_CONFIG, CONFIG));
    spi.fltErrCnt  = 3U; // more faults than good refreshes can clear in 20 cycles
    spi.wdRfrLimit = 60U;
    refreshTimes(20U);
    EXPECT_EQ(0U, spi.releases);
    EXPECT_EQ(3U, watchdog.getDiagnostics().faultErrorCounter);
}

TEST_F(Fs26WatchdogTest, periodicCheckReadsTheCountersAndFlags)
{
    ASSERT_TRUE(watchdog.init(INIT_CONFIG, CONFIG));
    spi.requests.clear();
    refreshTimes(9U);
    EXPECT_EQ(0U, watchdog.getDiagnostics().checks);
    EXPECT_EQ(18U, spi.requests.size()); // 2 frames per refresh, nothing else
    refreshTimes(1U);
    EXPECT_EQ(1U, watchdog.getDiagnostics().checks);
    EXPECT_EQ(0U, watchdog.getDiagnostics().wdErrorCounter);
    EXPECT_EQ(0U, watchdog.getDiagnostics().badWdData);
    EXPECT_EQ(0U, watchdog.getDiagnostics().badWdTiming);
    EXPECT_EQ(fsStates::SAFETY_OUTPUTS_NOT_RELEASED, watchdog.getDiagnostics().fsStates);
}

TEST_F(Fs26WatchdogTest, rejectedRefreshesAreReportedAsDegraded)
{
    ASSERT_TRUE(watchdog.init(INIT_CONFIG, CONFIG));
    // The device considers every refresh mistimed while the MCU sees no error.
    spi.windowClosed = true;
    refreshTimes(10U);
    EXPECT_EQ(State::DEGRADED, watchdog.getState());
    EXPECT_TRUE(watchdog.getDiagnostics().configMismatch);
    EXPECT_EQ(1U, watchdog.getDiagnostics().badWdTiming);
    EXPECT_EQ(0U, watchdog.getDiagnostics().badWdData);
    EXPECT_NE(0U, watchdog.getDiagnostics().wdErrorCounter);
    // The flags were cleared by the check and are counted per check.
    EXPECT_EQ(0U, spi.regs[reg::FS_DIAG_SAFETY1] & diagSafety1::BAD_WD_TIMING);
    // Refreshes continue (the FS26 decides on the reaction).
    EXPECT_TRUE(watchdog.refresh());
}

TEST_F(Fs26WatchdogTest, initTimingErrorDoesNotCountAsDegraded)
{
    // An MCU-only reset: the first refresh lands in the closed window.
    ASSERT_TRUE(watchdog.init(INIT_CONFIG, CONFIG));
    spi.windowClosed = true;
    Fs26Watchdog second(spi);
    ASSERT_TRUE(second.init(INIT_CONFIG, CONFIG));
    EXPECT_EQ(1U, spi.badRefreshes);
    EXPECT_EQ(State::NORMAL, second.getState());
    spi.windowClosed = false;
    for (uint32_t i = 0U; i < 10U; ++i)
    {
        ASSERT_TRUE(second.refresh());
    }
    EXPECT_EQ(State::NORMAL, second.getState());
    EXPECT_EQ(0U, second.getDiagnostics().badWdTiming);
}

TEST_F(Fs26WatchdogTest, regCorruptAfterInitIsDegraded)
{
    Fs26Watchdog::InitConfig broken = INIT_CONFIG;
    broken.registers[0].notValue    = 0xFFFEU; // twin does not match
    ASSERT_TRUE(watchdog.init(broken, CONFIG));
    EXPECT_TRUE(spi.regCorrupt);
    EXPECT_EQ(State::DEGRADED, watchdog.getState());
    EXPECT_TRUE(watchdog.getDiagnostics().configMismatch);
}

TEST_F(Fs26WatchdogTest, prepareResetReturnsTheDeviceToInitFs)
{
    ASSERT_TRUE(watchdog.init(INIT_CONFIG, CONFIG));
    refreshTimes(5U);
    EXPECT_TRUE(watchdog.prepareReset());
    EXPECT_EQ(1U, spi.gotoInits);
    EXPECT_EQ(fsStates::INIT_FS, spi.fsState);
    EXPECT_TRUE(watchdog.getDiagnostics().resetPrepared);
    EXPECT_TRUE(watchdog.getDiagnostics().gotoInitDone);
    EXPECT_EQ(7U, spi.goodRefreshes);

    // Refreshes are no-ops now so the window is not closed again.
    uint32_t const transfers = spi.transfers;
    EXPECT_TRUE(watchdog.refresh());
    EXPECT_EQ(transfers, spi.transfers);
    EXPECT_EQ(fsStates::INIT_FS, spi.fsState);

    // The next boot configures the device again.
    Fs26Watchdog next(spi);
    ASSERT_TRUE(next.init(INIT_CONFIG, CONFIG));
    EXPECT_TRUE(next.getDiagnostics().initFsSeen);
    EXPECT_EQ(State::NORMAL, next.getState());
}

TEST_F(Fs26WatchdogTest, prepareResetGivesUpAfterABoundedPoll)
{
    ASSERT_TRUE(watchdog.init(INIT_CONFIG, CONFIG));
    spi.ignoreGotoInit       = true;
    uint32_t const transfers = spi.transfers;
    EXPECT_FALSE(watchdog.prepareReset());
    EXPECT_EQ(1U, spi.gotoInits);
    EXPECT_FALSE(watchdog.getDiagnostics().gotoInitDone);
    EXPECT_TRUE(watchdog.getDiagnostics().resetPrepared);
    // refresh (2 frames) + GOTO_INIT + the bounded FS_STATES polls
    EXPECT_EQ(transfers + 3U + 20U, spi.transfers);
}

TEST_F(Fs26WatchdogTest, prepareResetReportsAMissingInitFs)
{
    ASSERT_TRUE(watchdog.init(INIT_CONFIG, CONFIG));
    spi.failTransfersRemaining = 1000U;
    EXPECT_FALSE(watchdog.prepareReset());
    EXPECT_TRUE(watchdog.getDiagnostics().resetPrepared);
    EXPECT_FALSE(watchdog.getDiagnostics().gotoInitDone);
}

} // namespace
