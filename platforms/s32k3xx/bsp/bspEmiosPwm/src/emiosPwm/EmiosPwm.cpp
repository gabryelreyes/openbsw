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

namespace
{
// Unified channel modes (C[MODE], see the S32K3xx Reference Manual, eMIOS)
uint32_t const MODE_GPIO_OUTPUT           = 0x01U;
uint32_t const MODE_MCB_UP_INTERNAL_CLOCK = 0x50U;
uint32_t const MODE_OPWMB_FLAG_ON_B_MATCH = 0x60U;

// counter bus select (C[BSL])
uint32_t const BUS_A    = 0U;
uint32_t const INTERNAL = 3U;

// MCB up counting runs from 1 to A, so A has to be at least 2.
uint32_t const MIN_PERIOD_TICKS = 2U;
uint32_t const MAX_PERIOD_TICKS = eMIOS_A_A_MASK;

uint32_t const HZ_PER_MHZ = 1000000U;
} // namespace

namespace bios
{

uint16_t const EmiosPwm::MAX_DUTY;
uint8_t const EmiosPwm::NUMBER_OF_CHANNELS;

EmiosPwm::EmiosPwm(eMIOS_Type& emios, Configuration const& config)
: _emios(emios), _config(config), _ticksPerUs(0U), _periodUs(0U), _duty(), _state()
{}

bsp::BspReturnCode EmiosPwm::init()
{
    uint32_t const prescaler = _config.prescaler;
    if ((prescaler < 1U) || (prescaler > (eMIOS_MCR_GPRE_MASK >> eMIOS_MCR_GPRE_SHIFT) + 1U))
    {
        return bsp::BSP_ERROR;
    }
    uint32_t const counterClockHz = _config.clockHz / prescaler;
    if ((counterClockHz % HZ_PER_MHZ) != 0U)
    {
        return bsp::BSP_ERROR;
    }
    _ticksPerUs           = counterClockHz / HZ_PER_MHZ;
    uint32_t const period = periodTicks(_config.periodUs);
    if ((_config.timeBaseChannel >= NUMBER_OF_CHANNELS) || (period < MIN_PERIOD_TICKS)
        || (period > MAX_PERIOD_TICKS))
    {
        return bsp::BSP_ERROR;
    }
    _periodUs = _config.periodUs;

    // Global prescaler value; it is enabled by start() once all channels using
    // it are configured. No freeze in debug mode, so the outputs keep running
    // while the core is halted.
    _emios.MCR   = eMIOS_MCR_GPRE(prescaler - 1U);
    _emios.OUDIS = 0U;
    _emios.UCDIS = 0U;

    // Time base: MCB up counting from 1 to A on the internal, prescaled
    // clock. Mode changes go through GPIO mode; A written in GPIO mode loads
    // both the active and the shadow register.
    auto& timeBase = _emios.CH.UC[_config.timeBaseChannel];
    timeBase.C     = MODE_GPIO_OUTPUT;
    timeBase.C2    = timeBase.C2 & ~eMIOS_C2_UCEXTPRE_MASK;
    timeBase.CNT   = 1U;
    timeBase.A     = period;
    timeBase.C     = eMIOS_C_MODE(MODE_MCB_UP_INTERNAL_CLOCK) | eMIOS_C_BSL(INTERNAL);
    timeBase.C     = timeBase.C | eMIOS_C_UCPREN_MASK;
    return bsp::BSP_OK;
}

bsp::BspReturnCode EmiosPwm::start()
{
    _emios.MCR = _emios.MCR | eMIOS_MCR_GPREN_MASK | eMIOS_MCR_GTBE_MASK;
    return bsp::BSP_OK;
}

bsp::BspReturnCode EmiosPwm::initChannel(uint8_t const channel)
{
    if (channel >= NUMBER_OF_CHANNELS)
    {
        return bsp::BSP_NOT_SUPPORTED;
    }
    if (channel == _config.timeBaseChannel)
    {
        return bsp::BSP_ERROR;
    }
    _duty[channel]  = 0U;
    _state[channel] = STOPPED;
    loadChannel(channel);
    return bsp::BSP_OK;
}

bsp::BspReturnCode EmiosPwm::startChannel(uint8_t const channel)
{
    if (!isOutputChannel(channel))
    {
        return bsp::BSP_ERROR;
    }
    _duty[channel] = 0U;
    loadChannel(channel);
    // OPWMB on counter bus A with EDPOL = 0: the B match (end of the period)
    // drives the output high, the A match drives it low. An A = 0 match at
    // the period boundary has precedence over the B match of the previous
    // period, so the output stays low (0 %); with A = B the B match has
    // precedence, so the output stays high (100 %).
    _emios.CH.UC[channel].C
        = eMIOS_C_MODE(MODE_OPWMB_FLAG_ON_B_MATCH) | eMIOS_C_BSL(BUS_A) | eMIOS_C_UCPREN_MASK;
    _state[channel] = RUNNING;
    return bsp::BSP_OK;
}

bsp::BspReturnCode EmiosPwm::stopChannel(uint8_t const channel)
{
    if (!isOutputChannel(channel))
    {
        return bsp::BSP_ERROR;
    }
    _duty[channel]  = 0U;
    _state[channel] = STOPPED;
    loadChannel(channel);
    return bsp::BSP_OK;
}

bsp::BspReturnCode EmiosPwm::setDuty(uint8_t const channel, uint16_t const duty)
{
    if (!isOutputChannel(channel))
    {
        return bsp::BSP_NOT_SUPPORTED;
    }
    _duty[channel]          = (duty > MAX_DUTY) ? MAX_DUTY : duty;
    _emios.CH.UC[channel].A = dutyTicks(_duty[channel]);
    return bsp::BSP_OK;
}

uint16_t EmiosPwm::getDuty(uint8_t const channel) const
{
    if (!isOutputChannel(channel))
    {
        return 0U;
    }
    return _duty[channel];
}

bsp::BspReturnCode EmiosPwm::setPeriod(uint16_t const periodUs)
{
    uint32_t const period = periodTicks(periodUs);
    if ((period < MIN_PERIOD_TICKS) || (period > MAX_PERIOD_TICKS))
    {
        return bsp::BSP_ERROR;
    }
    _periodUs                               = periodUs;
    // The new values are taken over at the next period boundary.
    _emios.CH.UC[_config.timeBaseChannel].A = period;
    for (uint8_t channel = 0U; channel < NUMBER_OF_CHANNELS; ++channel)
    {
        if (isOutputChannel(channel))
        {
            _emios.CH.UC[channel].B = period;
            _emios.CH.UC[channel].A = dutyTicks(_duty[channel]);
        }
    }
    return bsp::BSP_OK;
}

bool EmiosPwm::isOutputChannel(uint8_t const channel) const
{
    return (channel < NUMBER_OF_CHANNELS) && (_state[channel] != UNUSED);
}

uint32_t EmiosPwm::periodTicks(uint16_t const periodUs) const
{
    return static_cast<uint32_t>(periodUs) * _ticksPerUs;
}

uint32_t EmiosPwm::dutyTicks(uint16_t const duty) const
{
    return (periodTicks(_periodUs) * duty + (MAX_DUTY / 2U)) / MAX_DUTY;
}

/**
 * Puts a channel into GPIO output mode (output low) and loads its period
 * and duty. In GPIO mode the writes to A and B reach both the active and the
 * shadow registers.
 */
void EmiosPwm::loadChannel(uint8_t const channel)
{
    auto& uc = _emios.CH.UC[channel];
    uc.C     = eMIOS_C_MODE(MODE_GPIO_OUTPUT);
    uc.C2    = uc.C2 & ~eMIOS_C2_UCEXTPRE_MASK;
    uc.A     = dutyTicks(_duty[channel]);
    uc.B     = periodTicks(_periodUs);
    uc.C     = uc.C | eMIOS_C_UCPREN_MASK;
}

} // namespace bios
