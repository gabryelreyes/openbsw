/********************************************************************************
 * Copyright (c) 2026 Accenture
 *
 * This program and the accompanying materials are made available under the
 * terms of the Apache License Version 2.0 which is available at
 * https://www.apache.org/licenses/LICENSE-2.0
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/

#include "bsp/Lpspi.h"

namespace
{
// Poll bound per frame. A 32-bit frame takes 64 us at the slowest SCK the
// driver is meant for (0.5 MHz) and one poll iteration a few core cycles, so
// this is a generous multiple of the frame time while keeping the time a
// caller may spend with interrupts suspended on a dead link in the
// sub-millisecond range.
uint32_t const POLL_LIMIT = 10000U;

uint8_t const MAX_PCS         = 3U;
uint8_t const MIN_FRAME_BITS  = 8U;
uint8_t const MAX_FRAME_BITS  = 32U;
uint32_t const MAX_PRESCALE   = 7U;
uint32_t const MAX_SCKDIV     = 255U;
uint32_t const MAX_DELAY      = 255U;
uint32_t const NS_PER_US      = 1000U;
uint32_t const HZ_PER_MHZ     = 1000000U;
uint32_t const SR_CLEAR_FLAGS = LPSPI_SR_WCF_MASK | LPSPI_SR_FCF_MASK | LPSPI_SR_TCF_MASK
                                | LPSPI_SR_TEF_MASK | LPSPI_SR_REF_MASK | LPSPI_SR_DMF_MASK;

/** Integer division rounding up. */
uint32_t divideUp(uint32_t const numerator, uint32_t const denominator)
{
    return (numerator + denominator - 1U) / denominator;
}
} // namespace

namespace bsp
{

uint8_t Lpspi::cyclesForNs(uint32_t const ns, uint32_t const clockHz)
{
    // cycles = ns * clock / 1e9, rounded up, with the clock in whole MHz so
    // the product fits into 32 bits. The delay fields count at least (n + 1)
    // cycles of the (prescaled) clock, hence the decrement; with a prescaler
    // the delays only get longer than requested.
    uint32_t const cycles = divideUp(ns * divideUp(clockHz, HZ_PER_MHZ), NS_PER_US);
    uint32_t const field  = (cycles > 0U) ? (cycles - 1U) : 0U;
    return static_cast<uint8_t>((field > MAX_DELAY) ? MAX_DELAY : field);
}

bool Lpspi::init(Config const& config)
{
    _instance = nullptr;
    if ((config.instance == nullptr) || (config.pcs > MAX_PCS)
        || (config.frameBits < MIN_FRAME_BITS) || (config.frameBits > MAX_FRAME_BITS)
        || (config.sckHz == 0U) || (config.functionalClockHz == 0U)
        || (config.sckHz > (config.functionalClockHz / 2U)))
    {
        return false;
    }

    // SCK = functional clock / (2^prescale * (SCKDIV + 2)): pick the smallest
    // prescaler whose divider fits and never exceed the requested frequency.
    uint32_t prescale = 0U;
    uint32_t sckDiv   = 0U;
    bool found        = false;
    for (; prescale <= MAX_PRESCALE; ++prescale)
    {
        uint32_t const divider = divideUp(config.functionalClockHz, config.sckHz << prescale);
        if (divider < 2U)
        {
            sckDiv = 0U;
            found  = true;
            break;
        }
        if ((divider - 2U) <= MAX_SCKDIV)
        {
            sckDiv = divider - 2U;
            found  = true;
            break;
        }
    }
    if (!found)
    {
        return false;
    }

    LPSPI_Type& lpspi = *config.instance;

    // Software reset, then disabled with empty FIFOs.
    lpspi.CR = LPSPI_CR_RST_MASK;
    lpspi.CR = 0U;
    lpspi.CR = LPSPI_CR_RTF_MASK | LPSPI_CR_RRF_MASK;

    // Controller mode, PCS active low, SIN input / SOUT output, no stall.
    lpspi.CFGR0 = 0U;
    lpspi.CFGR1 = LPSPI_CFGR1_MASTER_MASK;

    // Clock configuration. A write to CCR also derives CCR1 (SCKSET/SCKHLD
    // from SCKDIV, PCSPCS/SCKSCK from DBT), so CCR is written as one word.
    uint32_t const pcsToSck = cyclesForNs(config.pcsToSckNs, config.functionalClockHz);
    uint32_t const sckToPcs = cyclesForNs(config.sckToPcsNs, config.functionalClockHz);
    uint32_t const pcsIdle  = cyclesForNs(config.pcsIdleNs, config.functionalClockHz);
    lpspi.CCR = LPSPI_CCR_SCKPCS(sckToPcs) | LPSPI_CCR_PCSSCK(pcsToSck) | LPSPI_CCR_DBT(pcsIdle)
                | LPSPI_CCR_SCKDIV(sckDiv);

    // Receive data flag as soon as one word is available.
    lpspi.FCR = 0U;

    // Transmit command: one frame per PCS assertion (no CONT), MSB first.
    _tcr = (config.cpol ? LPSPI_TCR_CPOL_MASK : 0U) | (config.cpha ? LPSPI_TCR_CPHA_MASK : 0U)
           | LPSPI_TCR_PRESCALE(prescale) | LPSPI_TCR_PCS(config.pcs)
           | LPSPI_TCR_FRAMESZ(static_cast<uint32_t>(config.frameBits) - 1U);

    lpspi.SR = SR_CLEAR_FLAGS;
    // Keep the clock running while the core is halted by a debugger so a
    // frame in flight completes instead of leaving PCS asserted.
    lpspi.CR = LPSPI_CR_DBGEN_MASK | LPSPI_CR_MEN_MASK;

    _instance = config.instance;
    return true;
}

void Lpspi::deinit()
{
    if (_instance != nullptr)
    {
        _instance->CR = LPSPI_CR_RTF_MASK | LPSPI_CR_RRF_MASK;
        _instance->CR = 0U;
        _instance     = nullptr;
    }
}

bool Lpspi::transfer(uint32_t const tx, uint32_t& rx)
{
    if (_instance == nullptr)
    {
        return false;
    }
    LPSPI_Type& lpspi = *_instance;

    lpspi.SR  = SR_CLEAR_FLAGS;
    // The command word is pushed through the transmit FIFO ahead of the data;
    // the data word starts the frame.
    lpspi.TCR = _tcr;
    lpspi.TDR = tx;

    bool received = false;
    for (uint32_t timeout = POLL_LIMIT; timeout > 0U; --timeout)
    {
        if ((lpspi.SR & LPSPI_SR_RDF_MASK) != 0U)
        {
            received = true;
            break;
        }
    }
    if (!received)
    {
        // Drop whatever is left so the next frame starts clean.
        lpspi.CR = lpspi.CR | LPSPI_CR_RTF_MASK | LPSPI_CR_RRF_MASK;
        return false;
    }
    rx = lpspi.RDR;

    // Wait for the transfer to complete (PCS deasserted) before returning so
    // consecutive frames respect the configured PCS idle time. A frame that
    // never completes is treated like a lost one.
    bool completed = false;
    for (uint32_t timeout = POLL_LIMIT; timeout > 0U; --timeout)
    {
        if ((lpspi.SR & LPSPI_SR_TCF_MASK) != 0U)
        {
            completed = true;
            break;
        }
    }
    lpspi.SR = LPSPI_SR_TCF_MASK;
    if (!completed)
    {
        lpspi.CR = lpspi.CR | LPSPI_CR_RTF_MASK | LPSPI_CR_RRF_MASK;
    }
    return completed;
}

} // namespace bsp
