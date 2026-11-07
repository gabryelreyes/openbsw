/********************************************************************************
 * Copyright (c) 2026 Accenture
 *
 * This program and the accompanying materials are made available under the
 * terms of the Apache License Version 2.0 which is available at
 * https://www.apache.org/licenses/LICENSE-2.0
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/

#include "fs26/Fs26Device.h"
#include "FakeSpi.h"
#include "fs26/Fs26Registers.h"

#include <gtest/gtest.h>

namespace
{
using namespace ::fs26;

struct Fs26DeviceTest : ::testing::Test
{
    FakeSpi spi;
    Fs26Device device{spi};
};

TEST_F(Fs26DeviceTest, readReturnsRegisterContentAndStatus)
{
    uint16_t value = 0U;
    ASSERT_TRUE(device.read(reg::M_DEVICEID, value));
    EXPECT_EQ(FakeSpi::CHALLENGER_DEVICE_ID, value);
    EXPECT_EQ(1U, device.getStats().transfers);
    EXPECT_EQ(status::FS_EN, device.getStats().lastStatus);
    ASSERT_EQ(1U, spi.requests.size());
    EXPECT_EQ(reg::M_DEVICEID, spi.requests[0].address);
    EXPECT_FALSE(spi.requests[0].write);
}

TEST_F(Fs26DeviceTest, writeStoresTheValue)
{
    ASSERT_TRUE(device.write(reg::FS_INTB_MASK, 0x1234U));
    EXPECT_EQ(0x1234U, spi.regs[reg::FS_INTB_MASK]);
    uint16_t value = 0U;
    ASSERT_TRUE(device.read(reg::FS_INTB_MASK, value));
    EXPECT_EQ(0x1234U, value);
    EXPECT_EQ(2U, device.getStats().transfers);
}

TEST_F(Fs26DeviceTest, writeVerifiedComparesTheReadBackWithTheMask)
{
    EXPECT_TRUE(device.writeVerified(reg::FS_INTB_MASK, 0x00FFU));
    EXPECT_EQ(0U, device.getStats().verifyErrors);

    // M_DEVICEID is read only in the model: the read-back differs.
    EXPECT_FALSE(device.writeVerified(reg::M_DEVICEID, 0x0000U));
    EXPECT_EQ(1U, device.getStats().verifyErrors);

    // The counter bits of FS_I_WD_CFG are read only; masked out they do not matter.
    spi.wdErrCnt = 3U;
    EXPECT_TRUE(device.writeVerified(reg::FS_I_WD_CFG, 0x4200U, wdCfg::CONFIG_MASK));
    EXPECT_FALSE(device.writeVerified(reg::FS_I_WD_CFG, 0x4200U));
}

TEST_F(Fs26DeviceTest, writeInitPairWritesRegisterAndTwinInOrder)
{
    ASSERT_TRUE(device.writeInitPair(reg::FS_I_FSSM, 0x50C0U, 0xAF3FU, fssm::CONFIG_MASK));
    ASSERT_EQ(4U, spi.requests.size());
    EXPECT_EQ(reg::FS_I_FSSM, spi.requests[0].address);
    EXPECT_TRUE(spi.requests[0].write);
    EXPECT_EQ(0x50C0U, spi.requests[0].data);
    EXPECT_EQ(reg::FS_I_NOT_FSSM, spi.requests[1].address);
    EXPECT_TRUE(spi.requests[1].write);
    EXPECT_EQ(0xAF3FU, spi.requests[1].data);
    EXPECT_EQ(reg::FS_I_FSSM, spi.requests[2].address);
    EXPECT_FALSE(spi.requests[2].write);
    EXPECT_EQ(reg::FS_I_NOT_FSSM, spi.requests[3].address);
    EXPECT_FALSE(spi.requests[3].write);
    EXPECT_EQ(0U, device.getStats().verifyErrors);
}

TEST_F(Fs26DeviceTest, writeInitPairFailsOutsideInitFs)
{
    spi.fsState = fsStates::NORMAL;
    EXPECT_FALSE(device.writeInitPair(reg::FS_I_FSSM, 0x0000U, 0xFFFFU, fssm::CONFIG_MASK));
    EXPECT_EQ(1U, device.getStats().verifyErrors);
    EXPECT_NE(0U, spi.regs[reg::FS_DIAG_SAFETY1] & diagSafety1::SPI_FS_REQ);
}

TEST_F(Fs26DeviceTest, linkErrorsAreCounted)
{
    uint16_t value             = 0U;
    spi.failTransfersRemaining = 1U;
    EXPECT_FALSE(device.read(reg::M_STATUS, value));
    EXPECT_EQ(1U, device.getStats().spiErrors);
    EXPECT_EQ(0U, device.getStats().crcErrors);

    spi.corruptResponsesRemaining = 1U;
    EXPECT_FALSE(device.read(reg::M_STATUS, value));
    EXPECT_EQ(1U, device.getStats().spiErrors);
    EXPECT_EQ(1U, device.getStats().crcErrors);

    EXPECT_TRUE(device.read(reg::M_STATUS, value));
    EXPECT_EQ(3U, device.getStats().transfers);

    device.resetStats();
    EXPECT_EQ(0U, device.getStats().transfers);
    EXPECT_EQ(0U, device.getStats().spiErrors);
    EXPECT_EQ(0U, device.getStats().crcErrors);
}

TEST_F(Fs26DeviceTest, statusFlagsAreCounted)
{
    spi.regs[reg::FS_DIAG_SAFETY1] = diagSafety1::BAD_WD_DATA | diagSafety1::SPI_FS_CRC;
    uint16_t value                 = 0U;
    ASSERT_TRUE(device.read(reg::M_STATUS, value));
    ASSERT_TRUE(device.read(reg::M_STATUS, value));
    EXPECT_EQ(2U, device.getStats().fsFlagFrames);
    EXPECT_EQ(2U, device.getStats().comFlagFrames);
    EXPECT_EQ(status::FS_EN | status::FS_G | status::COM_G, device.getStats().lastStatus);
}

} // namespace
