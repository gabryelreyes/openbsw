/********************************************************************************
 * Copyright (c) 2026 Accenture
 *
 * This program and the accompanying materials are made available under the
 * terms of the Apache License Version 2.0 which is available at
 * https://www.apache.org/licenses/LICENSE-2.0
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/

#include "lifecycle/StaticBsp.h"

#include <bsp/Uart.h>
#include <bsp/timer/SystemTimer.h>
#include <outputPwm/OutputPwm.h>

#ifdef PLATFORM_SUPPORT_SBC_WATCHDOG
#include "bsp/sbc/SbcConfig.h"
#include "fs26/Fs26Registers.h"
#include "safeSbc/SbcAccess.h"
#endif

#include <cstdio>

void StaticBsp::init()
{
    ::bsp::Uart::getInstance(::bsp::Uart::Id::TERMINAL).init();
#ifdef PLATFORM_SUPPORT_SBC_WATCHDOG
    // First after the console: the FS26 must leave INIT_FS within 256 ms of
    // the reset release when the watchdog is enforced, and a failure here
    // should be visible on the console.
    initSbc();
#endif
    initSystemTimer();

    _output.init(0U);
    _digitalInput.init(0U);
    ::bios::OutputPwm::init();

    _adc.init();
    _adc.start();
    if (!::bios::AnalogInput::isCalibrated())
    {
        (void)printf("ADC1 calibration failed\r\n");
    }
}

void StaticBsp::cyclic()
{
    _digitalInput.cyclic();
    _adc.cyclic();
}

#ifdef PLATFORM_SUPPORT_SBC_WATCHDOG
namespace platform
{
StaticBsp& getStaticBsp();

::fs26::Fs26Watchdog& getSbcWatchdog() { return getStaticBsp().getSbcWatchdog(); }
} // namespace platform

void StaticBsp::initSbc()
{
    ::bsp::sbcConfigureSpiPins();
    if (!_sbcSpi.init(::bsp::sbcSpiConfig()))
    {
        (void)printf("FS26 SPI init failed\r\n");
        return;
    }
    (void)_sbcWatchdog.init(::bsp::SBC_INIT_CONFIG, ::bsp::SBC_WATCHDOG_CONFIG);
    ::fs26::Fs26Watchdog::Diagnostics const& d = _sbcWatchdog.getDiagnostics();
    uint8_t const devId = static_cast<uint8_t>(d.deviceId & ::fs26::deviceId::DEV_ID_MASK);
    (void)printf(
        "FS26 id 0x%04x (%s) state %s",
        d.deviceId,
        ::fs26::deviceId::isChallenger(devId) ? "challenger" : "simple",
        ::fs26::Fs26Watchdog::toString(d.state));
    if (d.state == ::fs26::Fs26Watchdog::State::FAILED)
    {
        (void)printf(" (%s)", ::fs26::Fs26Watchdog::toString(d.failReason));
    }
    (void)printf(
        "%s%s\r\n",
        d.initFsSeen ? ", init_fs seen" : "",
        d.configMismatch ? ", config mismatch" : "");
}
#endif // PLATFORM_SUPPORT_SBC_WATCHDOG
