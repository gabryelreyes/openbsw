/********************************************************************************
 * Copyright (c) 2026 Accenture
 *
 * This program and the accompanying materials are made available under the
 * terms of the Apache License Version 2.0 which is available at
 * https://www.apache.org/licenses/LICENSE-2.0
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/

#include "fs26/Fs26Command.h"

#include "fs26/Fs26Registers.h"
#include "util/format/SharedStringWriter.h"

namespace fs26
{
using ::util::command::CommandContext;
using ::util::format::SharedStringWriter;

DEFINE_COMMAND_GROUP_GET_INFO_BEGIN(Fs26Command, "fs26", "FS26 safety SBC")
COMMAND_GROUP_COMMAND(1U, "id", "Print the device id")
COMMAND_GROUP_COMMAND(2U, "state", "Print the watchdog state")
COMMAND_GROUP_COMMAND(3U, "stats", "Print the watchdog and link statistics")
COMMAND_GROUP_COMMAND(4U, "rd", "Read a register: rd <addr>")
COMMAND_GROUP_COMMAND(5U, "wr", "Write a register: wr <addr> <value>")
DEFINE_COMMAND_GROUP_GET_INFO_END;

Fs26Command::Fs26Command(Fs26Watchdog const& watchdog, ISpi& spi)
: _watchdog(watchdog), _device(spi)
{}

char const* Fs26Command::stateName(Fs26Watchdog::State const state)
{
    switch (state)
    {
        case Fs26Watchdog::State::NORMAL:   return "NORMAL";
        case Fs26Watchdog::State::DEBUG:    return "DEBUG";
        case Fs26Watchdog::State::DEGRADED: return "DEGRADED";
        case Fs26Watchdog::State::FAILED:   return "FAILED";
        default:                            return "UNINIT";
    }
}

char const* Fs26Command::failReasonName(Fs26Watchdog::FailReason const reason)
{
    switch (reason)
    {
        case Fs26Watchdog::FailReason::SPI_LINK:           return "spi link";
        case Fs26Watchdog::FailReason::UNSUPPORTED_DEVICE: return "unsupported device";
        case Fs26Watchdog::FailReason::REFRESH:            return "refresh";
        default:                                           return "none";
    }
}

void Fs26Command::executeCommand(CommandContext& context, uint8_t const idx)
{
    // SharedStringWriter::printf is variadic by design.
    // NOLINTBEGIN(cppcoreguidelines-pro-type-vararg)
    switch (idx)
    {
        case 1U: // "id"
        {
            if (!context.checkEol())
            {
                break;
            }
            uint16_t id = 0U;
            SharedStringWriter out(context);
            if (_device.read(reg::M_DEVICEID, id))
            {
                uint8_t const devId = static_cast<uint8_t>(id & deviceId::DEV_ID_MASK);
                static_cast<void>(out.printf(
                    "FS26 id 0x%04x family 0x%x device 0x%02x (%s)\r\n",
                    id,
                    (id & deviceId::FAM_ID_MASK) >> deviceId::FAM_ID_SHIFT,
                    devId,
                    deviceId::isChallenger(devId) ? "challenger" : "simple"));
            }
            else
            {
                static_cast<void>(out.printf("FS26 id read failed\r\n"));
            }
            break;
        }
        case 2U: // "state"
        {
            if (!context.checkEol())
            {
                break;
            }
            Fs26Watchdog::Diagnostics const& d = _watchdog.getDiagnostics();
            SharedStringWriter out(context);
            static_cast<void>(out.printf(
                "FS26 state %s (fail reason %s)\r\n",
                stateName(d.state),
                failReasonName(d.failReason)));
            static_cast<void>(out.printf(
                "  debug mode %u, init_fs seen %u, config mismatch %u, fs0b released %u\r\n",
                d.debugMode ? 1U : 0U,
                d.initFsSeen ? 1U : 0U,
                d.configMismatch ? 1U : 0U,
                d.fs0bReleased ? 1U : 0U));
            static_cast<void>(out.printf(
                "  FS_STATES at init 0x%04x, last 0x%04x, reset prepared %u, goto_init done %u\r\n",
                d.fsStatesAtInit,
                d.fsStates,
                d.resetPrepared ? 1U : 0U,
                d.gotoInitDone ? 1U : 0U));
            break;
        }
        case 3U: // "stats"
        {
            if (!context.checkEol())
            {
                break;
            }
            Fs26Watchdog::Diagnostics const& d = _watchdog.getDiagnostics();
            Fs26Device::Stats const& s         = _watchdog.getDevice().getStats();
            SharedStringWriter out(context);
            static_cast<void>(out.printf(
                "refreshes %u, failed %u, retries %u, consecutive failures %u, checks %u\r\n",
                d.refreshes,
                d.failedRefreshes,
                d.retries,
                d.consecutiveFailures,
                d.checks));
            static_cast<void>(out.printf(
                "wd error counter %u, wd refresh counter %u, fault error counter %u\r\n",
                d.wdErrorCounter,
                d.wdRefreshCounter,
                d.faultErrorCounter));
            static_cast<void>(
                out.printf("bad wd data %u, bad wd timing %u\r\n", d.badWdData, d.badWdTiming));
            static_cast<void>(out.printf(
                "frames %u, spi errors %u, crc errors %u, verify errors %u\r\n",
                s.transfers,
                s.spiErrors,
                s.crcErrors,
                s.verifyErrors));
            static_cast<void>(out.printf(
                "fs flag frames %u, com flag frames %u, last status 0x%02x\r\n",
                s.fsFlagFrames,
                s.comFlagFrames,
                s.lastStatus));
            break;
        }
        case 4U: // "rd"
        {
            uint32_t const address = context.scanIntToken<uint32_t>();
            static_cast<void>(
                context.check(reg::isValidAddress(static_cast<uint8_t>(address & 0xFFU))));
            if (!context.checkEol())
            {
                break;
            }
            uint16_t value = 0U;
            SharedStringWriter out(context);
            if (_device.read(static_cast<uint8_t>(address), value))
            {
                static_cast<void>(out.printf(
                    "reg 0x%02x = 0x%04x (status 0x%02x)\r\n",
                    address,
                    value,
                    _device.getStats().lastStatus));
            }
            else
            {
                static_cast<void>(out.printf("reg 0x%02x read failed\r\n", address));
            }
            break;
        }
        case 5U: // "wr"
        {
            uint32_t const address = context.scanIntToken<uint32_t>();
            uint32_t const value   = context.scanIntToken<uint32_t>();
            uint8_t const address8 = static_cast<uint8_t>(address & 0xFFU);
            // The INIT_FS registers belong to the boot configuration and the
            // answer register to the watchdog: both are off limits here.
            static_cast<void>(context.check(
                reg::isValidAddress(address8) && (!reg::isInitRegister(address8))
                && (address8 != reg::FS_WD_ANSWER) && (value <= 0xFFFFU)));
            if (!context.checkEol())
            {
                break;
            }
            SharedStringWriter out(context);
            if (_device.write(address8, static_cast<uint16_t>(value)))
            {
                static_cast<void>(out.printf("reg 0x%02x <- 0x%04x\r\n", address, value));
            }
            else
            {
                static_cast<void>(out.printf("reg 0x%02x write failed\r\n", address));
            }
            break;
        }
        default:
        {
            break;
        }
    }
    // NOLINTEND(cppcoreguidelines-pro-type-vararg)
}

} // namespace fs26
