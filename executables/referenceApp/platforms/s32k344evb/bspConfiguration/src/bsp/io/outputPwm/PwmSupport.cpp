/********************************************************************************
 * Copyright (c) 2026 Accenture
 *
 * This program and the accompanying materials are made available under the
 * terms of the Apache License Version 2.0 which is available at
 * https://www.apache.org/licenses/LICENSE-2.0
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/

#include "bsp/io/outputPwm/PwmSupport.h"

#include "bsp/io/outputPwm/PwmSupportConfiguration.hpp"
#include "io/Io.h"
#include "mcu/mcu.h"

namespace bios
{

PwmSupport::PwmSupport() : _emios1(*IP_EMIOS_1, EMIOS_1_PWM_CONFIGURATION) {}

void PwmSupport::init()
{
    if (_emios1.init() != bsp::BSP_OK)
    {
        // configuration does not fit the eMIOS counter: no PWM, the LEDs stay
        // digital outputs and OutputPwm reports BSP_ERROR for the channels
        return;
    }
    (void)_emios1.initChannel(EVAL_LED_GREEN_PWM_CONFIGURATION.emiosChannel);
    (void)_emios1.initChannel(EVAL_LED_BLUE_PWM_CONFIGURATION.emiosChannel);

    (void)OutputPwm::setDynamicClient(OutputPwm::EVAL_LED_GREEN_PWM, 0U, this);
    (void)OutputPwm::setDynamicClient(OutputPwm::EVAL_LED_BLUE_PWM, 1U, this);
}

void PwmSupport::start()
{
    (void)_emios1.start();
    // The channels idle low, so the pads switch over to the eMIOS without a
    // glitch once the channels run.
    (void)_emios1.startChannel(EVAL_LED_GREEN_PWM_CONFIGURATION.emiosChannel);
    (void)Io::setConfiguration(
        EVAL_LED_GREEN_PWM_CONFIGURATION.pin, EVAL_LED_GREEN_PWM_CONFIGURATION.pad);
    (void)_emios1.startChannel(EVAL_LED_BLUE_PWM_CONFIGURATION.emiosChannel);
    (void)Io::setConfiguration(
        EVAL_LED_BLUE_PWM_CONFIGURATION.pin, EVAL_LED_BLUE_PWM_CONFIGURATION.pad);
}

void PwmSupport::stop()
{
    (void)_emios1.stopChannel(EVAL_LED_GREEN_PWM_CONFIGURATION.emiosChannel);
    (void)Io::setDefaultConfiguration(EVAL_LED_GREEN_PWM_CONFIGURATION.pin);
    (void)_emios1.stopChannel(EVAL_LED_BLUE_PWM_CONFIGURATION.emiosChannel);
    (void)Io::setDefaultConfiguration(EVAL_LED_BLUE_PWM_CONFIGURATION.pin);
}

void PwmSupport::shutdown()
{
    stop();

    (void)OutputPwm::clrDynamicClient(OutputPwm::EVAL_LED_GREEN_PWM);
    (void)OutputPwm::clrDynamicClient(OutputPwm::EVAL_LED_BLUE_PWM);
}

// The eMIOS takes duty updates over at the period boundary, there is no
// immediate update.
bsp::BspReturnCode
PwmSupport::setDuty(uint16_t const chan, uint16_t const duty, bool /* immediateUpdate */)
{
    switch (chan)
    {
        case 0U: return _emios1.setDuty(EVAL_LED_GREEN_PWM_CONFIGURATION.emiosChannel, duty);
        case 1U: return _emios1.setDuty(EVAL_LED_BLUE_PWM_CONFIGURATION.emiosChannel, duty);
        default: return bsp::BSP_NOT_SUPPORTED;
    }
}

// Both LEDs run on the eMIOS_1 time base, so the period is shared.
bsp::BspReturnCode PwmSupport::setPeriod(uint16_t const chan, uint16_t const period)
{
    switch (chan)
    {
        case 0U:
        case 1U: return _emios1.setPeriod(period);
        default: return bsp::BSP_NOT_SUPPORTED;
    }
}

} // namespace bios
