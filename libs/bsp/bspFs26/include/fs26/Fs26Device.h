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

#include "fs26/ISpi.h"

#include <cstdint>

namespace fs26
{
/**
 * Register access to the FS26 over an ISpi link: builds the request frames,
 * checks the CRC of the responses and keeps link statistics. Every access is
 * a single frame; there is no retry at this level.
 */
class Fs26Device
{
public:
    struct Stats
    {
        uint32_t transfers;     // frames exchanged
        uint32_t spiErrors;     // ISpi::transfer() returned false
        uint32_t crcErrors;     // response with a bad CRC
        uint32_t verifyErrors;  // read-back after a write did not match
        uint32_t fsFlagFrames;  // responses with the FS_G status bit set
        uint32_t comFlagFrames; // responses with the COM_G status bit set
        uint8_t lastStatus;     // status byte of the last valid response
    };

    explicit Fs26Device(ISpi& spi);

    /** Reads a register. \return false on a link or CRC error. */
    bool read(uint8_t address, uint16_t& value);

    /** Writes a register without reading it back. \return false on a link or CRC error. */
    bool write(uint8_t address, uint16_t value);

    /**
     * Writes a register and reads it back.
     * \param readMask bits compared on read-back (read-only bits are excluded)
     * \return false on a link or CRC error or if the read-back differs
     */
    bool writeVerified(uint8_t address, uint16_t value, uint16_t readMask = 0xFFFFU);

    /**
     * Writes an INIT_FS register and its NOT twin at the next address, each
     * verified by a read-back.
     */
    bool writeInitPair(uint8_t address, uint16_t value, uint16_t notValue, uint16_t readMask);

    Stats const& getStats() const { return _stats; }

    void resetStats();

private:
    bool exchange(uint32_t tx, uint16_t& data);

    ISpi& _spi;
    Stats _stats;
};

} // namespace fs26
