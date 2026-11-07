/********************************************************************************
 * Copyright (c) 2026 Accenture
 *
 * This program and the accompanying materials are made available under the
 * terms of the Apache License Version 2.0 which is available at
 * https://www.apache.org/licenses/LICENSE-2.0
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/

#include "fs26/Frame.h"

#include "fs26/Fs26Registers.h"

namespace
{
uint8_t const CRC_POLYNOMIAL  = 0x1DU;
uint8_t const CRC_INIT        = 0xFFU;
uint32_t const ADDRESS_SHIFT  = 25U;
uint32_t const ADDRESS_MASK   = 0x7FU;
uint32_t const WRITE_BIT      = (1U << 24U);
uint32_t const DATA_SHIFT     = 8U;
uint32_t const DATA_MASK      = 0xFFFFU;
uint32_t const STATUS_SHIFT   = 24U;
uint32_t const CRC_MASK       = 0xFFU;
uint32_t const BYTES_COVERED  = 3U;
uint32_t const FIRST_BYTE_POS = 24U;
} // namespace

namespace fs26
{

uint8_t crc8(uint32_t const frame)
{
    uint8_t crc = CRC_INIT;
    for (uint32_t byte = 0U; byte < BYTES_COVERED; ++byte)
    {
        uint32_t const shift = FIRST_BYTE_POS - (byte * 8U);
        crc ^= static_cast<uint8_t>((frame >> shift) & 0xFFU);
        for (uint32_t bit = 0U; bit < 8U; ++bit)
        {
            if ((crc & 0x80U) != 0U)
            {
                crc = static_cast<uint8_t>((crc << 1U) ^ CRC_POLYNOMIAL);
            }
            else
            {
                crc = static_cast<uint8_t>(crc << 1U);
            }
        }
    }
    return crc;
}

uint32_t buildRead(uint8_t const address)
{
    uint32_t const frame = (static_cast<uint32_t>(address) & ADDRESS_MASK) << ADDRESS_SHIFT;
    return frame | crc8(frame);
}

uint32_t buildWrite(uint8_t const address, uint16_t const data)
{
    uint32_t const frame = ((static_cast<uint32_t>(address) & ADDRESS_MASK) << ADDRESS_SHIFT)
                           | WRITE_BIT | (static_cast<uint32_t>(data) << DATA_SHIFT);
    return frame | crc8(frame);
}

bool parseResponse(uint32_t const frame, Response& response)
{
    if (crc8(frame) != static_cast<uint8_t>(frame & CRC_MASK))
    {
        return false;
    }
    response.status = static_cast<uint8_t>(frame >> STATUS_SHIFT);
    response.data   = static_cast<uint16_t>((frame >> DATA_SHIFT) & DATA_MASK);
    return true;
}

bool parseRequest(uint32_t const frame, Request& request)
{
    if (crc8(frame) != static_cast<uint8_t>(frame & CRC_MASK))
    {
        return false;
    }
    request.address = static_cast<uint8_t>((frame >> ADDRESS_SHIFT) & ADDRESS_MASK);
    request.write   = (frame & WRITE_BIT) != 0U;
    request.data    = static_cast<uint16_t>((frame >> DATA_SHIFT) & DATA_MASK);
    return true;
}

uint16_t challengerAnswer(uint16_t const token)
{
    uint32_t const value = (static_cast<uint32_t>(token) * 4U) + 6U - 4U;
    return static_cast<uint16_t>((~value) / 4U);
}

uint16_t releaseKey(uint16_t const token, uint16_t const selector)
{
    uint16_t mirrored = 0U;
    for (uint32_t bit = 0U; bit < 16U; ++bit)
    {
        mirrored = static_cast<uint16_t>(mirrored << 1U) | ((token >> bit) & 1U);
    }
    return static_cast<uint16_t>(
        (selector & static_cast<uint16_t>(~release::KEY_MASK))
        | (static_cast<uint16_t>(~mirrored) & release::KEY_MASK));
}

} // namespace fs26
