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

#include "mcu/mcu.h"

#include <cstdint>

namespace bsp
{
/**
 * Minimal polling SPI controller driver on the S32K3xx LPSPI peripheral.
 *
 * One call to transfer() exchanges a single frame of up to 32 bits with the
 * peripheral chip select asserted for exactly the frame length, which is what
 * register-style SPI devices (e.g. the FS26 system basis chip) expect. No
 * interrupts, no DMA, no FIFO batching. The pin multiplexing and the
 * peripheral clock gate are configured by the board, not by this driver.
 */
class Lpspi
{
public:
    struct Config
    {
        /** LPSPI instance, e.g. IP_LPSPI_0. */
        LPSPI_Type* instance;
        /** Functional clock of the instance in Hz (board clock tree). */
        uint32_t functionalClockHz;
        /** Requested SCK frequency in Hz; the driver picks the next lower reachable one. */
        uint32_t sckHz;
        /** Peripheral chip select line, 0..3. */
        uint8_t pcs;
        /** Clock polarity: false = SCK idles low. */
        bool cpol;
        /** Clock phase: false = data captured on the first SCK edge. */
        bool cpha;
        /** Bits per frame, 8..32. */
        uint8_t frameBits;
        /** Minimum delay from PCS assertion to the first SCK edge. */
        uint16_t pcsToSckNs;
        /** Minimum delay from the last SCK edge to PCS deassertion. */
        uint16_t sckToPcsNs;
        /** Minimum PCS high time between two frames. */
        uint16_t pcsIdleNs;
    };

    Lpspi() = default;

    /**
     * Resets and configures the instance as a controller and enables it.
     * \return false if the configuration is out of range (SCK not reachable,
     * invalid frame size or PCS); the instance stays disabled then.
     */
    bool init(Config const& config);

    /** Disables the instance. */
    void deinit();

    /**
     * Exchanges one frame. Blocks until the frame is complete, with a bounded
     * poll so a dead peripheral cannot stall the caller forever.
     * \param tx data to send, MSB first, right aligned in frameBits
     * \param rx received data, right aligned
     * \return true if the frame completed, false on timeout or if not initialized
     */
    bool transfer(uint32_t tx, uint32_t& rx);

    bool isInitialized() const { return _instance != nullptr; }

private:
    static uint8_t cyclesForNs(uint32_t ns, uint32_t clockHz);

    LPSPI_Type* _instance = nullptr;
    uint32_t _tcr         = 0U;
};

} // namespace bsp
