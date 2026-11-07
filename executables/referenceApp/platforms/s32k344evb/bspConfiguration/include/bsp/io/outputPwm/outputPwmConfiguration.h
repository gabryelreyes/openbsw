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

/**
 * PWM outputs: the green and the blue RGB LED, driven by eMIOS_1 through
 * PwmSupport (dynamic client) when PLATFORM_SUPPORT_PWM is on. Without it
 * the dynamic channels have no client, setting their duty cycle has no
 * effect (BSP_ERROR) and the LEDs are plain digital outputs (see
 * outputConfiguration.h).
 */
enum outputPwm
{
    _pwmStaticStart = 0,
    dummyPwm        = _pwmStaticStart,
    _pwmStaticEnd,
    _pwmDynamicStart = _pwmStaticEnd

    ,
    EVAL_LED_GREEN_PWM = _pwmDynamicStart,
    EVAL_LED_BLUE_PWM

    ,
    _pwmDynamicMark,
    _pwmChannelMax   = _pwmDynamicMark,
    PORT_UNAVAILABLE = _pwmChannelMax
};
