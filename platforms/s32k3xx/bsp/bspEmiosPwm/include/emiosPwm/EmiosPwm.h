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

#include "bsp/Bsp.h"
#include "mcu/mcu.h"

#include <cstdint>

namespace bios
{

/**
 * PWM output driver for one S32K3xx eMIOS instance.
 *
 * One type X channel, the time base, runs in MCB mode (modulus counter
 * buffered, up counting on its internal clock) and drives the global counter
 * bus A. The output channels run in OPWMB mode (output PWM buffered) on
 * counter bus A, so all outputs of an instance share one period. Duty cycle
 * and period updates are buffered by the hardware and take effect at the
 * next period boundary.
 *
 * The eMIOS counter of the S32K344 is 16 bit wide. The global prescaler
 * divides the module clock down to the counter clock, which must be a whole
 * number of ticks per microsecond. With 10 ticks per microsecond the period
 * ranges from 1 us to 6553 us; the duty cycle is rounded to counter ticks, so
 * periods of 1000 us and above resolve every 0.01 % step.
 *
 * The outputs idle low: a channel is low in GPIO mode, at the start of OPWMB
 * mode and at 0 % duty. The pads are routed to the eMIOS by the board
 * configuration once the channels run.
 */
class EmiosPwm
{
public:
    /** 100 % duty cycle, the duty cycle unit is 0.01 % */
    static uint16_t const MAX_DUTY = 10000U;

    static uint8_t const NUMBER_OF_CHANNELS = eMIOS_CH_UC_UC_COUNT;

    struct Configuration
    {
        /** eMIOS module clock in Hz */
        uint32_t clockHz;
        /** global prescaler divide ratio (1..256), clockHz / prescaler = counter clock */
        uint16_t prescaler;
        /** type X channel used as time base on counter bus A */
        uint8_t timeBaseChannel;
        /** initial period in microseconds */
        uint16_t periodUs;
    };

    /**
     * \param emios  register block of the eMIOS instance
     * \param config configuration, referenced for the lifetime of the driver
     */
    EmiosPwm(eMIOS_Type& emios, Configuration const& config);

    /**
     * Configures the global prescaler and the time base channel. The counters
     * do not run yet.
     * \return BSP_ERROR if the configuration does not fit the counter
     */
    bsp::BspReturnCode init();

    /**
     * Starts the global prescaler and with it the time base.
     */
    bsp::BspReturnCode start();

    /**
     * Prepares an output channel: GPIO output mode driving low, period loaded,
     * 0 % duty. Call after init().
     * \return BSP_ERROR for the time base channel, BSP_NOT_SUPPORTED for a
     *         channel number outside the instance
     */
    bsp::BspReturnCode initChannel(uint8_t channel);

    /**
     * Switches a prepared channel to OPWMB mode with 0 % duty.
     */
    bsp::BspReturnCode startChannel(uint8_t channel);

    /**
     * Puts a running channel back into GPIO output mode driving low.
     */
    bsp::BspReturnCode stopChannel(uint8_t channel);

    /**
     * Sets the duty cycle of a prepared channel.
     * \param duty 0 .. MAX_DUTY (0.01 % steps), larger values are clamped
     */
    bsp::BspReturnCode setDuty(uint8_t channel, uint16_t duty);

    uint16_t getDuty(uint8_t channel) const;

    /**
     * Sets the period of the time base and reloads all prepared channels so
     * that their duty cycle is kept.
     * \param periodUs period in microseconds
     * \return BSP_ERROR if the period does not fit the counter
     */
    bsp::BspReturnCode setPeriod(uint16_t periodUs);

    uint16_t getPeriod() const { return _periodUs; }

private:
    enum ChannelState : uint8_t
    {
        UNUSED,
        STOPPED,
        RUNNING
    };

    bool isOutputChannel(uint8_t channel) const;
    uint32_t periodTicks(uint16_t periodUs) const;
    uint32_t dutyTicks(uint16_t duty) const;
    void loadChannel(uint8_t channel);

    eMIOS_Type& _emios;
    Configuration const& _config;
    uint32_t _ticksPerUs;
    uint16_t _periodUs;
    uint16_t _duty[NUMBER_OF_CHANNELS];
    ChannelState _state[NUMBER_OF_CHANNELS];
};

} // namespace bios
