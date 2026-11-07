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

#include <cstdint>

namespace fs26
{
/**
 * SPI link to the FS26: one 32-bit frame per call with the chip select
 * asserted for exactly 32 clocks. The board provides the implementation on
 * top of its SPI controller driver, the unit tests provide a fake.
 */
class ISpi
{
public:
    ISpi()                       = default;
    ISpi(ISpi const&)            = delete;
    ISpi& operator=(ISpi const&) = delete;

    /**
     * Exchanges one 32-bit frame.
     * \param tx frame to send, MSB first
     * \param rx frame received during the same 32 clocks
     * \return false if the transfer did not complete (timeout, link down)
     */
    virtual bool transfer(uint32_t tx, uint32_t& rx) = 0;

protected:
    ~ISpi() = default;
};

} // namespace fs26
