/********************************************************************************
 * Copyright (c) 2026 Accenture
 *
 * This program and the accompanying materials are made available under the
 * terms of the Apache License Version 2.0 which is available at
 * https://www.apache.org/licenses/LICENSE-2.0
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/

#include "fs26/Fs26Watchdog.h"

#include "fs26/Frame.h"
#include "fs26/Fs26Registers.h"

namespace fs26
{

Fs26Watchdog::Fs26Watchdog(ISpi& spi)
: _device(spi)
, _config()
, _diag()
, _refreshesSinceCheck(0U)
, _failedAtLastCheck(0U)
, _goodRefreshes(0U)
{}

char const* Fs26Watchdog::toString(State const state)
{
    switch (state)
    {
        case State::NORMAL:   return "NORMAL";
        case State::DEBUG:    return "DEBUG";
        case State::DEGRADED: return "DEGRADED";
        case State::FAILED:   return "FAILED";
        default:              return "UNINIT";
    }
}

char const* Fs26Watchdog::toString(FailReason const reason)
{
    switch (reason)
    {
        case FailReason::SPI_LINK:           return "spi link";
        case FailReason::UNSUPPORTED_DEVICE: return "unsupported device";
        case FailReason::REFRESH:            return "refresh";
        default:                             return "none";
    }
}

void Fs26Watchdog::fail(FailReason const reason)
{
    _diag.state      = State::FAILED;
    _diag.failReason = reason;
}

bool Fs26Watchdog::init(InitConfig const& initConfig, Config const& config)
{
    _config              = config;
    _diag                = Diagnostics();
    _refreshesSinceCheck = 0U;
    _failedAtLastCheck   = 0U;
    _goodRefreshes       = 0U;
    _device.resetStats();

    uint16_t deviceIdValue = 0U;
    if (!_device.read(reg::M_DEVICEID, deviceIdValue))
    {
        fail(FailReason::SPI_LINK);
        return false;
    }
    _diag.deviceId = deviceIdValue;
    uint16_t const familyId
        = static_cast<uint16_t>((deviceIdValue & deviceId::FAM_ID_MASK) >> deviceId::FAM_ID_SHIFT);
    uint8_t const devId = static_cast<uint8_t>(deviceIdValue & deviceId::DEV_ID_MASK);
    if ((familyId != deviceId::FAM_ID_FS26) || (!deviceId::isChallenger(devId)))
    {
        fail(FailReason::UNSUPPORTED_DEVICE);
        return false;
    }

    uint16_t states = 0U;
    if (!_device.read(reg::FS_STATES, states))
    {
        fail(FailReason::SPI_LINK);
        return false;
    }
    _diag.fsStatesAtInit = states;
    _diag.fsStates       = states;
    _diag.debugMode      = (states & fsStates::DBG_MODE) != 0U;

    bool configOk = true;
    if ((states & fsStates::STATE_MASK) == fsStates::INIT_FS)
    {
        _diag.initFsSeen = true;
        for (InitRegister const& r : initConfig.registers)
        {
            if (!_device.writeInitPair(r.address, r.value, r.notValue, r.readMask))
            {
                configOk = false;
            }
        }
    }
    else
    {
        configOk = verifyConfig(initConfig);
    }

    // The first refresh closes INIT_FS; after an MCU-only reset it may fall
    // into the closed part of a running window, which the FS26 counts as one
    // timing error. The flags of that are cleared below so the checks only
    // see what happens from now on.
    ++_diag.refreshes;
    if (!doRefresh())
    {
        ++_diag.failedRefreshes;
        ++_diag.consecutiveFailures;
    }
    else
    {
        ++_goodRefreshes;
    }
    clearDiagnosticFlags();

    if (_config.exitDebugMode && _diag.debugMode)
    {
        (void)_device.write(reg::FS_STATES, fsStates::EXIT_DBG_MODE);
    }
    if (_device.read(reg::FS_STATES, states))
    {
        _diag.fsStates  = states;
        _diag.debugMode = (states & fsStates::DBG_MODE) != 0U;
        if ((states & fsStates::REG_CORRUPT) != 0U)
        {
            configOk = false;
        }
    }
    _diag.configMismatch = !configOk;

    if (!configOk)
    {
        _diag.state = State::DEGRADED;
    }
    else
    {
        _diag.state = _diag.debugMode ? State::DEBUG : State::NORMAL;
    }
    return true;
}

bool Fs26Watchdog::verifyConfig(InitConfig const& initConfig)
{
    bool ok = true;
    for (InitRegister const& r : initConfig.registers)
    {
        uint16_t value = 0U;
        if ((!_device.read(r.address, value)) || ((value & r.readMask) != (r.value & r.readMask)))
        {
            ok = false;
        }
    }
    return ok;
}

void Fs26Watchdog::clearDiagnosticFlags()
{
    uint16_t flags = 0U;
    if (_device.read(reg::FS_DIAG_SAFETY1, flags) && ((flags & diagSafety1::CLEARABLE_MASK) != 0U))
    {
        (void)_device.write(reg::FS_DIAG_SAFETY1, flags & diagSafety1::CLEARABLE_MASK);
    }
}

bool Fs26Watchdog::doRefresh()
{
    uint16_t token = 0U;
    if (!_device.read(reg::FS_WD_TOKEN, token))
    {
        // Reading is side-effect free, so a second attempt is harmless.
        ++_diag.retries;
        if (!_device.read(reg::FS_WD_TOKEN, token))
        {
            return false;
        }
    }
    // The answer is not retried: the FS26 may have accepted the frame even if
    // the response was lost, and a second answer would hit the closed window.
    return _device.write(reg::FS_WD_ANSWER, challengerAnswer(token));
}

bool Fs26Watchdog::refresh()
{
    if ((_diag.state == State::UNINIT) || (_diag.state == State::FAILED))
    {
        return false;
    }
    if (_diag.resetPrepared)
    {
        return true;
    }

    ++_diag.refreshes;
    bool const ok = doRefresh();
    if (ok)
    {
        _diag.consecutiveFailures = 0U;
        ++_goodRefreshes;
    }
    else
    {
        ++_diag.failedRefreshes;
        ++_diag.consecutiveFailures;
        if (_diag.consecutiveFailures >= _config.maxConsecutiveFailures)
        {
            fail(FailReason::REFRESH);
            return false;
        }
    }

    ++_refreshesSinceCheck;
    if (_refreshesSinceCheck >= _config.checkInterval)
    {
        _refreshesSinceCheck = 0U;
        check();
    }
    return ok;
}

void Fs26Watchdog::check()
{
    ++_diag.checks;
    uint16_t value = 0U;
    if (_device.read(reg::FS_I_WD_CFG, value))
    {
        _diag.wdErrorCounter = static_cast<uint8_t>(value & wdCfg::WD_ERR_CNT_MASK);
        _diag.wdRefreshCounter
            = static_cast<uint8_t>((value & wdCfg::WD_RFR_CNT_MASK) >> wdCfg::WD_RFR_CNT_SHIFT);
    }
    if (_device.read(reg::FS_I_FSSM, value))
    {
        _diag.faultErrorCounter = static_cast<uint8_t>(value & fssm::FLT_ERR_CNT_MASK);
    }
    if (_device.read(reg::FS_STATES, value))
    {
        _diag.fsStates = value;
    }
    if (_device.read(reg::FS_DIAG_SAFETY1, value))
    {
        bool const badData   = (value & diagSafety1::BAD_WD_DATA) != 0U;
        bool const badTiming = (value & diagSafety1::BAD_WD_TIMING) != 0U;
        if (badData)
        {
            ++_diag.badWdData;
        }
        if (badTiming)
        {
            ++_diag.badWdTiming;
        }
        if ((value & diagSafety1::CLEARABLE_MASK) != 0U)
        {
            (void)_device.write(reg::FS_DIAG_SAFETY1, value & diagSafety1::CLEARABLE_MASK);
        }
        // The device rejected refreshes the MCU considered good: the answer
        // algorithm or the window configuration does not match.
        if ((badData || badTiming) && (_diag.failedRefreshes == _failedAtLastCheck)
            && (_diag.state != State::DEGRADED))
        {
            _diag.state          = State::DEGRADED;
            _diag.configMismatch = true;
        }
    }
    _failedAtLastCheck = _diag.failedRefreshes;

    if (_config.releaseFs0b && (!_diag.fs0bReleased) && (!_diag.debugMode)
        && (_diag.state != State::DEGRADED) && (_diag.faultErrorCounter == 0U)
        && (_goodRefreshes >= _config.goodRefreshesBeforeRelease)
        && ((_diag.fsStates & fsStates::STATE_MASK) == fsStates::SAFETY_OUTPUTS_NOT_RELEASED))
    {
        releaseFs0b();
    }
}

void Fs26Watchdog::releaseFs0b()
{
    // The key depends on the current token, which only changes with a good
    // refresh, so it is read right before the command.
    uint16_t token = 0U;
    if (!_device.read(reg::FS_WD_TOKEN, token))
    {
        return;
    }
    if (!_device.write(reg::FS_RELEASE_FS0B_FS1B, releaseKey(token, release::FS0B_ONLY)))
    {
        return;
    }
    uint16_t ios = 0U;
    if (_device.read(reg::FS_SAFE_IOS_1, ios))
    {
        _diag.fs0bReleased = (ios & safeIos1::FS0B_SNS) != 0U;
    }
}

bool Fs26Watchdog::prepareReset()
{
    if ((_diag.state == State::UNINIT) || (_diag.state == State::FAILED))
    {
        return false;
    }
    // Stop the cyclic refreshes first: a refresh in INIT_FS would close the
    // window again.
    _diag.resetPrepared = true;

    // GOTO_INIT is accepted right after a good refresh.
    if (!doRefresh())
    {
        ++_diag.failedRefreshes;
    }
    if (!_device.write(reg::FS_SAFE_IOS_1, safeIos1::GOTO_INIT))
    {
        return false;
    }
    for (uint32_t poll = 0U; poll < GOTO_INIT_POLLS; ++poll)
    {
        uint16_t states = 0U;
        if (_device.read(reg::FS_STATES, states))
        {
            _diag.fsStates = states;
            if ((states & fsStates::STATE_MASK) == fsStates::INIT_FS)
            {
                _diag.gotoInitDone = true;
                return true;
            }
        }
    }
    return false;
}

} // namespace fs26
