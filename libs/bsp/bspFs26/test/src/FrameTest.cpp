/********************************************************************************
 * Copyright (c) 2026 Accenture
 *
 * This program and the accompanying materials are made available under the
 * terms of the Apache License Version 2.0 which is available at
 * https://www.apache.org/licenses/LICENSE-2.0
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/

#include "fs26/Frame.h"
#include "fs26/Fs26Registers.h"

#include <gtest/gtest.h>

namespace
{
using namespace ::fs26;

// Reference frames computed with an independent CRC-8 (poly 0x1D, init 0xFF,
// no reflection, no final XOR) over the three upper bytes.
TEST(FrameTest, readFramesMatchReferenceValues)
{
    EXPECT_EQ(0x0000000EU, buildRead(reg::M_DEVICEID));
    EXPECT_EQ(0x04000008U, buildRead(reg::M_STATUS));
    EXPECT_EQ(0x800000CEU, buildRead(reg::FS_GRL_FLAGS));
    EXPECT_EQ(0x8A0000C1U, buildRead(reg::FS_I_WD_CFG));
    EXPECT_EQ(0x9C0000DCU, buildRead(reg::FS_WD_TOKEN));
    EXPECT_EQ(0xA80000F2U, buildRead(reg::FS_DIAG_SAFETY1));
    EXPECT_EQ(0xAE0000F7U, buildRead(reg::FS_STATES));
}

TEST(FrameTest, writeFramesMatchReferenceValues)
{
    EXPECT_EQ(0x9B5AB29CU, buildWrite(reg::FS_WD_ANSWER, 0x5AB2U));
    EXPECT_EQ(0xA3B2A52AU, buildWrite(reg::FS_RELEASE_FS0B_FS1B, 0xB2A5U));
}

TEST(FrameTest, crcIgnoresTheCrcByteOfTheFrame)
{
    EXPECT_EQ(crc8(0xAE0000F7U), crc8(0xAE000000U));
    EXPECT_EQ(0xF7U, crc8(0xAE000000U));
}

TEST(FrameTest, requestRoundTrip)
{
    Request request{};
    ASSERT_TRUE(parseRequest(buildWrite(reg::FS_WD_ANSWER, 0x1234U), request));
    EXPECT_EQ(reg::FS_WD_ANSWER, request.address);
    EXPECT_TRUE(request.write);
    EXPECT_EQ(0x1234U, request.data);

    ASSERT_TRUE(parseRequest(buildRead(reg::M_STATUS), request));
    EXPECT_EQ(reg::M_STATUS, request.address);
    EXPECT_FALSE(request.write);
    EXPECT_EQ(0U, request.data);

    EXPECT_FALSE(parseRequest(buildRead(reg::M_STATUS) ^ 0x01U, request));
}

TEST(FrameTest, responseIsParsedAndCrcChecked)
{
    Response response{};
    ASSERT_TRUE(parseResponse(0xC05AB264U, response));
    EXPECT_EQ(0xC0U, response.status);
    EXPECT_EQ(0x5AB2U, response.data);

    ASSERT_TRUE(parseResponse(0x0000000EU, response));
    EXPECT_EQ(0U, response.status);
    EXPECT_EQ(0U, response.data);

    ASSERT_TRUE(parseResponse(0xFFFFFF85U, response));
    EXPECT_EQ(0xFFU, response.status);
    EXPECT_EQ(0xFFFFU, response.data);

    EXPECT_FALSE(parseResponse(0xC05AB265U, response));
    EXPECT_FALSE(parseResponse(0xC05AB364U, response));
}

TEST(FrameTest, challengerAnswerUses32BitArithmetic)
{
    EXPECT_EQ(0xA54DU, challengerAnswer(0x5AB2U));
    EXPECT_EQ(0xFFFFU, challengerAnswer(0x0000U));
    EXPECT_EQ(0x0000U, challengerAnswer(0xFFFFU));
    EXPECT_EQ(0xEDCBU, challengerAnswer(0x1234U));
    EXPECT_EQ(0x7FFFU, challengerAnswer(0x8000U));
    EXPECT_EQ(0x5A5AU, challengerAnswer(0xA5A5U));
}

TEST(FrameTest, releaseKeyMirrorsAndInvertsTheToken)
{
    EXPECT_EQ(0x72A5U, releaseKey(0x5AB2U, release::FS0B_ONLY));
    EXPECT_EQ(0xB2A5U, releaseKey(0x5AB2U, release::BOTH));
    EXPECT_EQ(0xB0D8U, releaseKey(0xE4F0U, release::BOTH));
    EXPECT_EQ(0x70D8U, releaseKey(0xE4F0U, release::FS0B_ONLY));
}

TEST(FrameTest, registerClassification)
{
    EXPECT_TRUE(reg::isInitRegister(reg::FS_I_OVUV_SAFE_REACTION1));
    EXPECT_TRUE(reg::isInitRegister(reg::FS_NOT_WDW_DURATION));
    EXPECT_FALSE(reg::isInitRegister(reg::FS_GRL_FLAGS));
    EXPECT_FALSE(reg::isInitRegister(reg::FS_WD_ANSWER));
    EXPECT_TRUE(reg::isValidAddress(0x00U));
    EXPECT_TRUE(reg::isValidAddress(0x19U));
    EXPECT_FALSE(reg::isValidAddress(0x1AU));
    EXPECT_FALSE(reg::isValidAddress(0x3FU));
    EXPECT_TRUE(reg::isValidAddress(0x40U));
    EXPECT_TRUE(reg::isValidAddress(0x59U));
    EXPECT_FALSE(reg::isValidAddress(0x5AU));
    EXPECT_FALSE(reg::isValidAddress(0x7FU));
    EXPECT_TRUE(deviceId::isChallenger(0x06U));
    EXPECT_TRUE(deviceId::isChallenger(0x22U));
    EXPECT_FALSE(deviceId::isChallenger(0x02U));
    EXPECT_FALSE(deviceId::isChallenger(0x21U));
}

} // namespace
