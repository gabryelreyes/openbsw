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
#include "outputPwm/OutputPwm.h"

namespace bios
{

/**
 * PWM outputs of the S32K3X4EVB-T172: the green and the blue RGB LED are
 * driven by eMIOS_1 (PTA30 = eMIOS_1_CH13_H, PTA31 = eMIOS_1_CH14_H) with a
 * shared 250 Hz period. The red LED stays a plain digital output.
 *
 * PwmSupport is the dynamic client of OutputPwm for EVAL_LED_GREEN_PWM
 * (client channel 0) and EVAL_LED_BLUE_PWM (client channel 1). The channels
 * start with 0 % duty; the pads are routed to the eMIOS only while the
 * channels run, so the Output of the same LED has no effect then.
 */
class PwmSupport : public OutputPwm::IDynamicPwmClient
{
public:
    PwmSupport();

    /** Prepares the eMIOS channels and registers the dynamic client. */
    void init();
    /** Starts the channels with 0 % duty and routes the pads to the eMIOS. */
    void start();
    /** Stops the channels and gives the pads back to the digital outputs. */
    void stop();
    void shutdown();

    /** Duty 0 .. OutputPwm::MAX_DUTY; taken over at the next period boundary. */
    bsp::BspReturnCode setDuty(uint16_t chan, uint16_t duty, bool immediateUpdate) override;
    /** Period in microseconds, shared by all channels. */
    bsp::BspReturnCode setPeriod(uint16_t chan, uint16_t period) override;

private:
    EmiosPwm _emios1;
};

} // namespace bios
