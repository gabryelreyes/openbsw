/********************************************************************************
 * Copyright (c) 2026 Accenture
 *
 * This program and the accompanying materials are made available under the
 * terms of the Apache License Version 2.0 which is available at
 * https://www.apache.org/licenses/LICENSE-2.0
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/

#include "emiosPwm/EmiosPwm.h"

#include <gtest/gtest.h>

namespace
{
using bios::EmiosPwm;
using bsp::BSP_ERROR;
using bsp::BSP_NOT_SUPPORTED;
using bsp::BSP_OK;

uint8_t const TIME_BASE                   = 23U;
uint8_t const CHANNEL                     = 13U;
uint32_t const GPIO_OUTPUT_MODE           = eMIOS_C_MODE(0x01U);
uint32_t const MCB_UP_INTERNAL_CLOCK_MODE = eMIOS_C_MODE(0x50U);
uint32_t const OPWMB_MODE                 = eMIOS_C_MODE(0x60U);
uint32_t const INTERNAL_COUNTER           = eMIOS_C_BSL(3U);
uint32_t const COUNTER_BUS_A              = eMIOS_C_BSL(0U);

/**
 * eMIOS_1 of the S32K344: CORE_CLK 160 MHz, global prescaler 16 -> 10 ticks
 * per microsecond, 250 Hz (4000 us) default period.
 */
class EmiosPwmTest : public ::testing::Test
{
protected:
    EmiosPwmTest() : _emios(), _config{160000000U, 16U, TIME_BASE, 4000U}, _pwm(_emios, _config) {}

    void startWithChannel()
    {
        ASSERT_EQ(BSP_OK, _pwm.init());
        ASSERT_EQ(BSP_OK, _pwm.initChannel(CHANNEL));
        ASSERT_EQ(BSP_OK, _pwm.start());
        ASSERT_EQ(BSP_OK, _pwm.startChannel(CHANNEL));
    }

    eMIOS_Type _emios;
    EmiosPwm::Configuration const _config;
    EmiosPwm _pwm;
};

TEST_F(EmiosPwmTest, InitSetsTheGlobalPrescalerWithoutEnablingIt)
{
    EXPECT_EQ(BSP_OK, _pwm.init());
    EXPECT_EQ(eMIOS_MCR_GPRE(15U), _emios.MCR);
}

TEST_F(EmiosPwmTest, InitRunsTheTimeBaseAsModulusCounterOnItsInternalClock)
{
    EXPECT_EQ(BSP_OK, _pwm.init());
    EXPECT_EQ(
        MCB_UP_INTERNAL_CLOCK_MODE | INTERNAL_COUNTER | eMIOS_C_UCPREN_MASK,
        _emios.CH.UC[TIME_BASE].C);
    EXPECT_EQ(40000U, _emios.CH.UC[TIME_BASE].A);
    EXPECT_EQ(1U, _emios.CH.UC[TIME_BASE].CNT);
    EXPECT_EQ(0U, _emios.CH.UC[TIME_BASE].C2 & eMIOS_C2_UCEXTPRE_MASK);
    EXPECT_EQ(4000U, _pwm.getPeriod());
}

TEST_F(EmiosPwmTest, InitRejectsAPeriodThatDoesNotFitTheCounter)
{
    EmiosPwm::Configuration const config{160000000U, 16U, TIME_BASE, 7000U};
    EmiosPwm pwm(_emios, config);
    EXPECT_EQ(BSP_ERROR, pwm.init());
    EXPECT_EQ(0U, _emios.MCR);
    EXPECT_EQ(0U, _emios.CH.UC[TIME_BASE].C);
}

TEST_F(EmiosPwmTest, StartEnablesTheGlobalPrescalerAndTheTimeBases)
{
    EXPECT_EQ(BSP_OK, _pwm.init());
    EXPECT_EQ(BSP_OK, _pwm.start());
    EXPECT_EQ(eMIOS_MCR_GPRE(15U) | eMIOS_MCR_GPREN_MASK | eMIOS_MCR_GTBE_MASK, _emios.MCR);
}

TEST_F(EmiosPwmTest, InitChannelHoldsTheOutputLowInGpioModeWithThePeriodLoaded)
{
    EXPECT_EQ(BSP_OK, _pwm.init());
    EXPECT_EQ(BSP_OK, _pwm.initChannel(CHANNEL));
    EXPECT_EQ(GPIO_OUTPUT_MODE | eMIOS_C_UCPREN_MASK, _emios.CH.UC[CHANNEL].C);
    EXPECT_EQ(0U, _emios.CH.UC[CHANNEL].A);
    EXPECT_EQ(40000U, _emios.CH.UC[CHANNEL].B);
    EXPECT_EQ(0U, _pwm.getDuty(CHANNEL));
}

TEST_F(EmiosPwmTest, InitChannelRejectsTheTimeBaseAndUnknownChannels)
{
    EXPECT_EQ(BSP_OK, _pwm.init());
    EXPECT_EQ(BSP_ERROR, _pwm.initChannel(TIME_BASE));
    EXPECT_EQ(BSP_NOT_SUPPORTED, _pwm.initChannel(24U));
    EXPECT_EQ(
        MCB_UP_INTERNAL_CLOCK_MODE | INTERNAL_COUNTER | eMIOS_C_UCPREN_MASK,
        _emios.CH.UC[TIME_BASE].C);
}

TEST_F(EmiosPwmTest, StartChannelRunsBufferedOutputPwmOnCounterBusAWithDutyZero)
{
    startWithChannel();
    EXPECT_EQ(OPWMB_MODE | COUNTER_BUS_A | eMIOS_C_UCPREN_MASK, _emios.CH.UC[CHANNEL].C);
    EXPECT_EQ(0U, _emios.CH.UC[CHANNEL].A);
    EXPECT_EQ(40000U, _emios.CH.UC[CHANNEL].B);
}

TEST_F(EmiosPwmTest, StartChannelRequiresAnInitializedChannel)
{
    EXPECT_EQ(BSP_OK, _pwm.init());
    EXPECT_EQ(BSP_OK, _pwm.start());
    EXPECT_EQ(BSP_ERROR, _pwm.startChannel(CHANNEL));
    EXPECT_EQ(0U, _emios.CH.UC[CHANNEL].C);
}

TEST_F(EmiosPwmTest, SetDutyScalesTheDutyCycleToCounterTicks)
{
    startWithChannel();
    EXPECT_EQ(BSP_OK, _pwm.setDuty(CHANNEL, 5000U));
    EXPECT_EQ(20000U, _emios.CH.UC[CHANNEL].A);
    EXPECT_EQ(5000U, _pwm.getDuty(CHANNEL));
    EXPECT_EQ(BSP_OK, _pwm.setDuty(CHANNEL, 2500U));
    EXPECT_EQ(10000U, _emios.CH.UC[CHANNEL].A);
    EXPECT_EQ(BSP_OK, _pwm.setDuty(CHANNEL, EmiosPwm::MAX_DUTY));
    EXPECT_EQ(40000U, _emios.CH.UC[CHANNEL].A);
    EXPECT_EQ(BSP_OK, _pwm.setDuty(CHANNEL, 0U));
    EXPECT_EQ(0U, _emios.CH.UC[CHANNEL].A);
    EXPECT_EQ(40000U, _emios.CH.UC[CHANNEL].B);
}

TEST_F(EmiosPwmTest, SetDutyClampsToOneHundredPercent)
{
    startWithChannel();
    EXPECT_EQ(BSP_OK, _pwm.setDuty(CHANNEL, EmiosPwm::MAX_DUTY + 1U));
    EXPECT_EQ(40000U, _emios.CH.UC[CHANNEL].A);
    EXPECT_EQ(EmiosPwm::MAX_DUTY, _pwm.getDuty(CHANNEL));
}

TEST_F(EmiosPwmTest, SetDutyRoundsToTheNearestTick)
{
    startWithChannel();
    ASSERT_EQ(BSP_OK, _pwm.setPeriod(100U)); // 1000 ticks: 0.01 % = 0.1 tick
    EXPECT_EQ(BSP_OK, _pwm.setDuty(CHANNEL, 4U));
    EXPECT_EQ(0U, _emios.CH.UC[CHANNEL].A);
    EXPECT_EQ(BSP_OK, _pwm.setDuty(CHANNEL, 5U));
    EXPECT_EQ(1U, _emios.CH.UC[CHANNEL].A);
    EXPECT_EQ(BSP_OK, _pwm.setDuty(CHANNEL, 15U));
    EXPECT_EQ(2U, _emios.CH.UC[CHANNEL].A);
}

TEST_F(EmiosPwmTest, SetDutyRejectsChannelsThatAreNotInitialized)
{
    startWithChannel();
    EXPECT_EQ(BSP_NOT_SUPPORTED, _pwm.setDuty(14U, 5000U));
    EXPECT_EQ(0U, _emios.CH.UC[14U].A);
    EXPECT_EQ(BSP_NOT_SUPPORTED, _pwm.setDuty(TIME_BASE, 5000U));
    EXPECT_EQ(40000U, _emios.CH.UC[TIME_BASE].A);
    EXPECT_EQ(BSP_NOT_SUPPORTED, _pwm.setDuty(24U, 5000U));
}

TEST_F(EmiosPwmTest, SetPeriodReloadsTheTimeBaseAndRescalesTheChannels)
{
    startWithChannel();
    ASSERT_EQ(BSP_OK, _pwm.setDuty(CHANNEL, 2500U));
    EXPECT_EQ(BSP_OK, _pwm.setPeriod(2000U));
    EXPECT_EQ(20000U, _emios.CH.UC[TIME_BASE].A);
    EXPECT_EQ(20000U, _emios.CH.UC[CHANNEL].B);
    EXPECT_EQ(5000U, _emios.CH.UC[CHANNEL].A);
    EXPECT_EQ(2000U, _pwm.getPeriod());
    EXPECT_EQ(2500U, _pwm.getDuty(CHANNEL));
}

TEST_F(EmiosPwmTest, SetPeriodRejectsPeriodsOutsideTheCounterRange)
{
    startWithChannel();
    EXPECT_EQ(BSP_ERROR, _pwm.setPeriod(0U));
    EXPECT_EQ(BSP_ERROR, _pwm.setPeriod(6554U));
    EXPECT_EQ(40000U, _emios.CH.UC[TIME_BASE].A);
    EXPECT_EQ(40000U, _emios.CH.UC[CHANNEL].B);
    EXPECT_EQ(4000U, _pwm.getPeriod());
    EXPECT_EQ(BSP_OK, _pwm.setPeriod(6553U));
    EXPECT_EQ(65530U, _emios.CH.UC[TIME_BASE].A);
}

TEST_F(EmiosPwmTest, StopChannelHoldsTheOutputLowInGpioMode)
{
    startWithChannel();
    ASSERT_EQ(BSP_OK, _pwm.setDuty(CHANNEL, 5000U));
    EXPECT_EQ(BSP_OK, _pwm.stopChannel(CHANNEL));
    EXPECT_EQ(GPIO_OUTPUT_MODE | eMIOS_C_UCPREN_MASK, _emios.CH.UC[CHANNEL].C);
    EXPECT_EQ(0U, _emios.CH.UC[CHANNEL].A);
    EXPECT_EQ(0U, _pwm.getDuty(CHANNEL));
    EXPECT_EQ(BSP_ERROR, _pwm.stopChannel(14U));
}

TEST_F(EmiosPwmTest, StoppedChannelsRestartWithTheirPeriodAndDutyZero)
{
    startWithChannel();
    ASSERT_EQ(BSP_OK, _pwm.setDuty(CHANNEL, 5000U));
    ASSERT_EQ(BSP_OK, _pwm.stopChannel(CHANNEL));
    EXPECT_EQ(BSP_OK, _pwm.startChannel(CHANNEL));
    EXPECT_EQ(OPWMB_MODE | COUNTER_BUS_A | eMIOS_C_UCPREN_MASK, _emios.CH.UC[CHANNEL].C);
    EXPECT_EQ(0U, _emios.CH.UC[CHANNEL].A);
    EXPECT_EQ(40000U, _emios.CH.UC[CHANNEL].B);
}

TEST_F(EmiosPwmTest, ASlowerCounterClockScalesThePeriodRange)
{
    EmiosPwm::Configuration const config{80000000U, 16U, TIME_BASE, 4000U};
    EmiosPwm pwm(_emios, config);
    EXPECT_EQ(BSP_OK, pwm.init());
    EXPECT_EQ(eMIOS_MCR_GPRE(15U), _emios.MCR);
    EXPECT_EQ(20000U, _emios.CH.UC[TIME_BASE].A);
    EXPECT_EQ(BSP_OK, pwm.setPeriod(13107U));
    EXPECT_EQ(65535U, _emios.CH.UC[TIME_BASE].A);
    EXPECT_EQ(BSP_ERROR, pwm.setPeriod(13108U));
}

TEST_F(EmiosPwmTest, InitRejectsPrescalersOutsideTheGlobalPrescalerRange)
{
    EmiosPwm::Configuration const tooSmall{160000000U, 0U, TIME_BASE, 4000U};
    EmiosPwm::Configuration const tooLarge{160000000U, 257U, TIME_BASE, 4000U};
    EmiosPwm small(_emios, tooSmall);
    EmiosPwm large(_emios, tooLarge);
    EXPECT_EQ(BSP_ERROR, small.init());
    EXPECT_EQ(BSP_ERROR, large.init());
    EXPECT_EQ(0U, _emios.MCR);
}

TEST_F(EmiosPwmTest, InitRejectsATimeBaseChannelOutsideTheInstance)
{
    EmiosPwm::Configuration const config{160000000U, 16U, 24U, 4000U};
    EmiosPwm pwm(_emios, config);
    EXPECT_EQ(BSP_ERROR, pwm.init());
    EXPECT_EQ(0U, _emios.MCR);
}

TEST_F(EmiosPwmTest, SetPeriodRescalesEveryPreparedChannel)
{
    startWithChannel();
    ASSERT_EQ(BSP_OK, _pwm.initChannel(14U)); // prepared, not started
    ASSERT_EQ(BSP_OK, _pwm.setDuty(CHANNEL, 2500U));
    ASSERT_EQ(BSP_OK, _pwm.setDuty(14U, 7500U));
    EXPECT_EQ(BSP_OK, _pwm.setPeriod(1000U));
    EXPECT_EQ(10000U, _emios.CH.UC[CHANNEL].B);
    EXPECT_EQ(2500U, _emios.CH.UC[CHANNEL].A);
    EXPECT_EQ(10000U, _emios.CH.UC[14U].B);
    EXPECT_EQ(7500U, _emios.CH.UC[14U].A);
    EXPECT_EQ(7500U, _pwm.getDuty(14U));
}

TEST_F(EmiosPwmTest, SetDutyOnAPreparedChannelIsKeptUntilItStarts)
{
    ASSERT_EQ(BSP_OK, _pwm.init());
    ASSERT_EQ(BSP_OK, _pwm.initChannel(CHANNEL));
    EXPECT_EQ(BSP_OK, _pwm.setDuty(CHANNEL, 5000U));
    EXPECT_EQ(20000U, _emios.CH.UC[CHANNEL].A);
    EXPECT_EQ(GPIO_OUTPUT_MODE | eMIOS_C_UCPREN_MASK, _emios.CH.UC[CHANNEL].C);
    EXPECT_EQ(BSP_OK, _pwm.startChannel(CHANNEL));
    EXPECT_EQ(0U, _emios.CH.UC[CHANNEL].A);
    EXPECT_EQ(0U, _pwm.getDuty(CHANNEL));
}

TEST_F(EmiosPwmTest, InitRejectsACounterClockThatIsNotAMultipleOfOneMegahertz)
{
    EmiosPwm::Configuration const config{160000000U, 3U, TIME_BASE, 4000U};
    EmiosPwm pwm(_emios, config);
    EXPECT_EQ(BSP_ERROR, pwm.init());
    EXPECT_EQ(0U, _emios.MCR);
}

} // anonymous namespace
