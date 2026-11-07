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

/**
 * FS26 SPI frame layout, 32 bits, MSB first.
 *
 * Request (MCU to FS26): bit 31 register space (0 main, 1 fail-safe) and bits
 * 30:25 register address, together the 7-bit address of the register map;
 * bit 24 read (0) / write (1); bits 23:8 data (0 for a read); bits 7:0 CRC.
 *
 * Response (FS26 to MCU): bits 31:24 device status flags; bits 23:8 register
 * content (for a write: the content before the write); bits 7:0 CRC.
 *
 * CRC-8 with polynomial 0x1D, initial value 0xFF, no reflection, no final
 * XOR, computed over the three upper bytes of the frame.
 */
namespace fs26
{

struct Response
{
    uint8_t status;
    uint16_t data;
};

/** CRC-8 over bits 31:8 of the frame; the CRC byte of the frame is ignored. */
uint8_t crc8(uint32_t frame);

uint32_t buildRead(uint8_t address);
uint32_t buildWrite(uint8_t address, uint16_t data);

/** \return false if the CRC of the received frame does not match. */
bool parseResponse(uint32_t frame, Response& response);

/** Extracts the fields of a request frame (used by the fake device in the tests). */
struct Request
{
    uint8_t address;
    bool write;
    uint16_t data;
};

/** \return false if the CRC of the request frame does not match. */
bool parseRequest(uint32_t frame, Request& request);

/**
 * Answer to a challenger watchdog token. The data sheet formula is
 * "token * 4 + 6 - 4, inverted, divided by 4" evaluated in 32-bit arithmetic
 * and truncated to 16 bits.
 */
uint16_t challengerAnswer(uint16_t token);

/**
 * Key of the FS_RELEASE_FS0B_FS1B command for the current token: the token
 * mirrored bitwise, inverted and truncated to 13 bits, combined with the
 * selector of the outputs to release (release::FS0B_ONLY, ...).
 */
uint16_t releaseKey(uint16_t token, uint16_t selector);

} // namespace fs26
