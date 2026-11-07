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

#include "emiosPwm/EmiosPwm.h"
#include "io/Io.h"

#include <cstdint>

namespace bios
{

/**
 * eMIOS_1 is clocked by CORE_CLK (160 MHz). The global prescaler 16 gives
 * 10 counter ticks per microsecond; channel 23 (type X) is the time base on
 * counter bus A. Default period 4000 us (250 Hz).
 */
EmiosPwm::Configuration const EMIOS_1_PWM_CONFIGURATION = {160000000U, 16U, 23U, 4000U};

/**
 * One PWM output: its eMIOS_1 channel, the IO of the LED and the pad
 * configuration that routes the pad to the eMIOS channel (SIUL2 MSCR source
 * signal select ALT2 = eMIOS_1_CHn_H on PTA30/PTA31).
 */
struct PwmChannelConfiguration
{
    uint8_t emiosChannel;
    Io::PinId pin;
    Io::PinConfiguration pad;
};

// PTA30 = eMIOS_1_CH13_H (type H channel on counter bus A)
PwmChannelConfiguration const EVAL_LED_GREEN_PWM_CONFIGURATION
    = {13U, Io::EVAL_LED_GREEN, {_PORTA_, PIN30, Io::_OUT, 0U, Io::NO_IMCR, Io::ALT2}};

// PTA31 = eMIOS_1_CH14_H (type H channel on counter bus A)
PwmChannelConfiguration const EVAL_LED_BLUE_PWM_CONFIGURATION
    = {14U, Io::EVAL_LED_BLUE, {_PORTA_, PIN31, Io::_OUT, 0U, Io::NO_IMCR, Io::ALT2}};

} // namespace bios
