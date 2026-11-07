/********************************************************************************
 * Copyright (c) 2026 Accenture
 *
 * This program and the accompanying materials are made available under the
 * terms of the Apache License Version 2.0 which is available at
 * https://www.apache.org/licenses/LICENSE-2.0
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/

#include "fs26/Fs26Command.h"
#include "FakeSpi.h"
#include "fs26/Fs26Registers.h"
#include "fs26/Fs26Watchdog.h"
#include "util/stream/SharedOutputStream.h"
#include "util/stream/StringBufferOutputStream.h"

#include <gtest/gtest.h>

#include <string>

namespace
{
using namespace ::fs26;
using ::util::command::ICommand;
using ::util::string::ConstString;

Fs26Watchdog::InitConfig const INIT_CONFIG = {{
    {reg::FS_I_OVUV_SAFE_REACTION1, 0x0000U, 0xFFFFU, 0xFFFFU},
    {reg::FS_I_OVUV_SAFE_REACTION2, 0x0000U, 0xFFFFU, 0xFFFFU},
    {reg::FS_I_SAFE_INPUTS, 0x0080U, 0xFFFFU, 0xFF7FU},
    {reg::FS_I_FSSM, 0x50C0U, 0xAF3FU, fssm::CONFIG_MASK},
    {reg::FS_I_WD_CFG, 0x4200U, 0xBDFFU, wdCfg::CONFIG_MASK},
    {reg::FS_WDW_DURATION, 0x804BU, 0x7FB4U, 0xFFFFU},
}};

Fs26Watchdog::Config const CONFIG = {false, true, 7U, 3U, 10U};

struct Fs26CommandTest : ::testing::Test
{
    FakeSpi spi;
    Fs26Watchdog watchdog{spi};
    Fs26Command command{watchdog, spi};

    std::string run(char const* const line, ICommand::Result const expected = ICommand::Result::OK)
    {
        ::util::stream::declare::StringBufferOutputStream<512> stream;
        ::util::stream::SharedOutputStream sharedStream(stream);
        ICommand::ExecuteResult const result = command.execute(ConstString(line), &sharedStream);
        EXPECT_EQ(expected, result.getResult()) << line;
        return std::string(stream.getString());
    }
};

TEST_F(Fs26CommandTest, idPrintsTheDeviceId)
{
    EXPECT_EQ("FS26 id 0x01c6 family 0x7 device 0x06 (challenger)\r\n", run("id"));
    spi.setDeviceId(FakeSpi::SIMPLE_DEVICE_ID);
    EXPECT_EQ("FS26 id 0x01c2 family 0x7 device 0x02 (simple)\r\n", run("id"));
    spi.failTransfersRemaining = 1U;
    EXPECT_EQ("FS26 id read failed\r\n", run("id"));
}

TEST_F(Fs26CommandTest, statePrintsTheWatchdogState)
{
    EXPECT_EQ(
        "FS26 state UNINIT (fail reason none)\r\n"
        "  debug mode 0, init_fs seen 0, config mismatch 0, fs0b released 0\r\n"
        "  FS_STATES at init 0x0000, last 0x0000, reset prepared 0, goto_init done 0\r\n",
        run("state"));
    spi.debugMode = true;
    ASSERT_TRUE(watchdog.init(INIT_CONFIG, CONFIG));
    EXPECT_EQ(
        "FS26 state DEBUG (fail reason none)\r\n"
        "  debug mode 1, init_fs seen 1, config mismatch 0, fs0b released 0\r\n"
        "  FS_STATES at init 0x2009, last 0x200a, reset prepared 0, goto_init done 0\r\n",
        run("state"));
}

TEST_F(Fs26CommandTest, statsPrintsTheCounters)
{
    ASSERT_TRUE(watchdog.init(INIT_CONFIG, CONFIG));
    for (uint32_t i = 0U; i < 10U; ++i)
    {
        ASSERT_TRUE(watchdog.refresh());
    }
    std::string const out = run("stats");
    EXPECT_NE(
        std::string::npos,
        out.find("refreshes 11, failed 0, retries 0, consecutive failures 0, checks 1\r\n"));
    EXPECT_NE(std::string::npos, out.find("wd error counter 0, wd refresh counter"));
    EXPECT_NE(std::string::npos, out.find("fault error counter 0\r\n"));
    EXPECT_NE(std::string::npos, out.find("bad wd data 0, bad wd timing 0\r\n"));
    EXPECT_NE(std::string::npos, out.find("spi errors 0, crc errors 0, verify errors 0\r\n"));
    EXPECT_NE(std::string::npos, out.find("last status 0x"));
}

TEST_F(Fs26CommandTest, rdReadsARegister)
{
    spi.debugMode = true;
    EXPECT_EQ("reg 0x57 = 0x2009 (status 0x40)\r\n", run("rd 0x57"));
    EXPECT_EQ("reg 0x00 = 0x01c6 (status 0x40)\r\n", run("rd 0"));
    EXPECT_EQ("", run("rd 0x30", ICommand::Result::BAD_VALUE));
    EXPECT_EQ("", run("rd 0x100", ICommand::Result::BAD_VALUE));
    EXPECT_EQ("", run("rd 0x57 1", ICommand::Result::UNEXPECTED_TOKEN));
    spi.failTransfersRemaining = 1U;
    EXPECT_EQ("reg 0x57 read failed\r\n", run("rd 0x57"));
}

TEST_F(Fs26CommandTest, wrWritesANonInitRegister)
{
    EXPECT_EQ("reg 0x56 <- 0x1234\r\n", run("wr 0x56 0x1234"));
    EXPECT_EQ(0x1234U, spi.regs[reg::FS_INTB_MASK]);
    // INIT_FS registers, the answer register, invalid addresses and values are rejected.
    EXPECT_EQ("", run("wr 0x45 0x4200", ICommand::Result::BAD_VALUE));
    EXPECT_EQ("", run("wr 0x4d 0x5ab2", ICommand::Result::BAD_VALUE));
    EXPECT_EQ("", run("wr 0x20 0", ICommand::Result::BAD_VALUE));
    EXPECT_EQ("", run("wr 0x56 0x10000", ICommand::Result::BAD_VALUE));
    EXPECT_EQ(0x4200U, spi.regs[reg::FS_I_WD_CFG]);
}

TEST_F(Fs26CommandTest, consoleAccessesDoNotTouchTheWatchdogStatistics)
{
    ASSERT_TRUE(watchdog.init(INIT_CONFIG, CONFIG));
    uint32_t const frames = watchdog.getDevice().getStats().transfers;
    (void)run("id");
    (void)run("rd 0x57");
    EXPECT_EQ(frames, watchdog.getDevice().getStats().transfers);
}

} // namespace
