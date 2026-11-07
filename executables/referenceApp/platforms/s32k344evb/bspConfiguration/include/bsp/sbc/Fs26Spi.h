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

#include "bsp/Lpspi.h"
#include "fs26/ISpi.h"
#include "interrupts/SuspendResumeAllInterruptsScopedLock.h"

namespace bios
{
/**
 * FS26 SPI link on an LPSPI instance. The link is used from the safety task
 * (watchdog refresh) and from the console task (fs26 command); each frame
 * runs with interrupts suspended so the two never interleave on the
 * peripheral. A frame takes about 7 us at 5 MHz.
 */
class Fs26Spi : public ::fs26::ISpi
{
public:
    explicit Fs26Spi(::bsp::Lpspi& spi) : _spi(spi) {}

    bool transfer(uint32_t const tx, uint32_t& rx) override
    {
        ::interrupts::SuspendResumeAllInterruptsScopedLock const lock;
        return _spi.transfer(tx, rx);
    }

private:
    ::bsp::Lpspi& _spi;
};

} // namespace bios
