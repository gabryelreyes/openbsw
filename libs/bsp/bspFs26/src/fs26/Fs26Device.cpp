/********************************************************************************
 * Copyright (c) 2026 Accenture
 *
 * This program and the accompanying materials are made available under the
 * terms of the Apache License Version 2.0 which is available at
 * https://www.apache.org/licenses/LICENSE-2.0
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/

#include "fs26/Fs26Device.h"

#include "fs26/Frame.h"
#include "fs26/Fs26Registers.h"

namespace fs26
{

Fs26Device::Fs26Device(ISpi& spi) : _spi(spi), _stats() {}

void Fs26Device::resetStats() { _stats = Stats(); }

bool Fs26Device::exchange(uint32_t const tx, uint16_t& data)
{
    ++_stats.transfers;
    uint32_t rx = 0U;
    if (!_spi.transfer(tx, rx))
    {
        ++_stats.spiErrors;
        return false;
    }
    Response response{};
    if (!parseResponse(rx, response))
    {
        ++_stats.crcErrors;
        return false;
    }
    _stats.lastStatus = response.status;
    if ((response.status & status::FS_G) != 0U)
    {
        ++_stats.fsFlagFrames;
    }
    if ((response.status & status::COM_G) != 0U)
    {
        ++_stats.comFlagFrames;
    }
    data = response.data;
    return true;
}

bool Fs26Device::read(uint8_t const address, uint16_t& value)
{
    return exchange(buildRead(address), value);
}

bool Fs26Device::write(uint8_t const address, uint16_t const value)
{
    uint16_t previous = 0U;
    return exchange(buildWrite(address, value), previous);
}

bool Fs26Device::writeVerified(uint8_t const address, uint16_t const value, uint16_t const readMask)
{
    if (!write(address, value))
    {
        return false;
    }
    uint16_t readBack = 0U;
    if (!read(address, readBack))
    {
        return false;
    }
    if ((readBack & readMask) != (value & readMask))
    {
        ++_stats.verifyErrors;
        return false;
    }
    return true;
}

bool Fs26Device::writeInitPair(
    uint8_t const address, uint16_t const value, uint16_t const notValue, uint16_t const readMask)
{
    // The NOT twin must be the next access after the register itself.
    if (!write(address, value))
    {
        return false;
    }
    if (!write(static_cast<uint8_t>(address + 1U), notValue))
    {
        return false;
    }
    uint16_t readBack = 0U;
    if (!read(address, readBack))
    {
        return false;
    }
    bool ok = ((readBack & readMask) == (value & readMask));
    if (!read(static_cast<uint8_t>(address + 1U), readBack))
    {
        return false;
    }
    ok = ok && ((readBack & readMask) == (notValue & readMask));
    if (!ok)
    {
        ++_stats.verifyErrors;
    }
    return ok;
}

} // namespace fs26
