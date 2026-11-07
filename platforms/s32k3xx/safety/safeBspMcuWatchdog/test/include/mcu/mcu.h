/********************************************************************************
 * Copyright (c) 2026 Accenture
 *
 * This program and the accompanying materials are made available under the
 * terms of the Apache License Version 2.0 which is available at
 * https://www.apache.org/licenses/LICENSE-2.0
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/

// Fake of the S32K344 registers used by the SWT watchdog driver. Takes the place of the
// platform mcu.h in the host test so that the register writes go to testable memory instead of
// the hardware. The register masks are copies of the NXP device headers.

#pragma once

#include <cstdint>
#include <vector>

namespace fake
{
/**
 * SWT register block with the behaviour the driver relies on:
 * - CR, TO, WN and SK are read-only while the soft lock (CR[SLK]) or the hard lock (CR[HLK]) is
 *   set; a write is ignored and recorded in writesWhileLocked.
 * - The hard lock cannot be cleared by software.
 * - SR is write-only: 0xC520 followed by 0xD928 clears the soft lock, 0xA602 followed by 0xB480
 *   (fixed service mode) counts as a service while the watchdog is enabled; any other value
 *   while enabled is an invalid access.
 * - IR[TIF] is write 1 to clear.
 * Writes to CR and SR while the interrupt lock depth reported by lockDepth() is zero are
 * counted in writesOutsideLock (the test installs lockDepth).
 */
struct SwtRegisters
{
    static constexpr uint32_t CR_WEN = 0x1U;
    static constexpr uint32_t CR_SLK = 0x10U;
    static constexpr uint32_t CR_HLK = 0x20U;

    struct LockedRegister
    {
        SwtRegisters& swt;
        uint32_t value;

        operator uint32_t() const { return value; }

        LockedRegister& operator=(uint32_t const newValue)
        {
            if (swt.isLocked())
            {
                ++swt.writesWhileLocked;
            }
            else
            {
                value = newValue;
            }
            return *this;
        }
    };

    struct ControlRegister : LockedRegister
    {
        ControlRegister& operator=(uint32_t const newValue)
        {
            swt.recordWrite();
            if (swt.isLocked())
            {
                ++swt.writesWhileLocked;
            }
            else
            {
                // the hard lock stays set once set
                value = newValue | (value & CR_HLK);
                ++swt.controlWrites;
            }
            return *this;
        }
    };

    struct InterruptRegister
    {
        uint32_t value;

        operator uint32_t() const { return value; }

        InterruptRegister& operator=(uint32_t const newValue)
        {
            value &= ~newValue;
            return *this;
        }
    };

    struct ServiceRegister
    {
        SwtRegisters& swt;

        ServiceRegister& operator=(uint32_t const key)
        {
            swt.recordWrite();
            swt.serviceWrites.push_back(key);
            swt.onServiceWrite(key);
            return *this;
        }
    };

    ControlRegister CR{{*this, 0U}};
    InterruptRegister IR{0U};
    LockedRegister TO{*this, 0U};
    LockedRegister WN{*this, 0U};
    ServiceRegister SR{*this};
    uint32_t CO = 0U;
    LockedRegister SK{*this, 0U};
    uint32_t RRR = 0U;

    // recorded accesses
    std::vector<uint32_t> serviceWrites;
    uint32_t writesWhileLocked = 0U;
    uint32_t controlWrites     = 0U;
    uint32_t services          = 0U;
    uint32_t invalidAccesses   = 0U;
    uint32_t writesOutsideLock = 0U;
    uint32_t (*lockDepth)()    = nullptr;

    SwtRegisters()                    = default;
    SwtRegisters(SwtRegisters const&) = delete;

    /** Restores the reset state (CR = 0xFF00010A, TO = 0x320, all others 0). */
    void reset()
    {
        CR.value = 0xFF00010AU;
        IR.value = 0U;
        TO.value = 0x320U;
        WN.value = 0U;
        SK.value = 0U;
        serviceWrites.clear();
        writesWhileLocked = 0U;
        controlWrites     = 0U;
        services          = 0U;
        invalidAccesses   = 0U;
        writesOutsideLock = 0U;
        _lastKey          = 0U;
    }

    bool isLocked() const { return (CR.value & (CR_SLK | CR_HLK)) != 0U; }

    bool isEnabled() const { return (CR.value & CR_WEN) != 0U; }

    void recordWrite()
    {
        if ((lockDepth != nullptr) && (lockDepth() == 0U))
        {
            ++writesOutsideLock;
        }
    }

private:
    void onServiceWrite(uint32_t const key)
    {
        if ((_lastKey == 0xC520U) && (key == 0xD928U))
        {
            CR.value &= ~CR_SLK;
        }
        else if (isEnabled())
        {
            if ((_lastKey == 0xA602U) && (key == 0xB480U))
            {
                ++services;
            }
            else if ((key != 0xA602U) && (key != 0xC520U))
            {
                ++invalidAccesses;
            }
        }
        _lastKey = key;
    }

    uint32_t _lastKey = 0U;
};

/** MC_RGM reset status registers, both write 1 to clear. */
struct RgmRegisters
{
    struct StatusRegister
    {
        uint32_t value;

        operator uint32_t() const { return value; }

        StatusRegister& operator=(uint32_t const newValue)
        {
            value &= ~newValue;
            return *this;
        }
    };

    StatusRegister DES{0U};
    StatusRegister FES{0U};
};

/** NVIC set/clear enable and clear pending registers acting on one enable/pending state. */
struct NvicRegisters
{
    static constexpr uint32_t NUMBER_OF_WORDS = 8U;

    struct SetRegister
    {
        uint32_t* state;

        operator uint32_t() const { return *state; }

        SetRegister& operator=(uint32_t const bits)
        {
            *state |= bits;
            return *this;
        }
    };

    struct ClearRegister
    {
        uint32_t* state;

        ClearRegister& operator=(uint32_t const bits)
        {
            *state &= ~bits;
            return *this;
        }
    };

    uint32_t enabled[NUMBER_OF_WORDS] = {};
    uint32_t pending[NUMBER_OF_WORDS] = {};
    SetRegister ISER[NUMBER_OF_WORDS];
    ClearRegister ICER[NUMBER_OF_WORDS];
    ClearRegister ICPR[NUMBER_OF_WORDS];

    NvicRegisters()
    {
        for (uint32_t i = 0U; i < NUMBER_OF_WORDS; ++i)
        {
            ISER[i] = SetRegister{&enabled[i]};
            ICER[i] = ClearRegister{&enabled[i]};
            ICPR[i] = ClearRegister{&pending[i]};
        }
    }

    NvicRegisters(NvicRegisters const&) = delete;

    bool isEnabled(uint32_t const irq) const
    {
        return (enabled[irq >> 5U] & (1U << (irq & 0x1FU))) != 0U;
    }

    bool isPending(uint32_t const irq) const
    {
        return (pending[irq >> 5U] & (1U << (irq & 0x1FU))) != 0U;
    }

    void reset()
    {
        for (uint32_t i = 0U; i < NUMBER_OF_WORDS; ++i)
        {
            enabled[i] = 0U;
            pending[i] = 0U;
        }
    }
};

extern SwtRegisters swt;
extern RgmRegisters rgm;
extern NvicRegisters nvic;
} // namespace fake

#define IP_SWT_0  (&::fake::swt)
#define IP_MC_RGM (&::fake::rgm)
#define NVIC      (&::fake::nvic)

// S32K344_COMMON.h
#define SWT0_IRQn 42

// S32K344_SWT.h
#define SWT_CR_WEN_MASK  (0x1U)
#define SWT_CR_FRZ_MASK  (0x2U)
#define SWT_CR_STP_MASK  (0x4U)
#define SWT_CR_SLK_MASK  (0x10U)
#define SWT_CR_HLK_MASK  (0x20U)
#define SWT_CR_ITR_MASK  (0x40U)
#define SWT_CR_WND_MASK  (0x80U)
#define SWT_CR_RIA_MASK  (0x100U)
#define SWT_CR_SMD_MASK  (0x600U)
#define SWT_IR_TIF_MASK  (0x1U)
#define SWT_TO_WTO_MASK  (0xFFFFFFFFU)
#define SWT_SR_WSC_MASK  (0xFFFFU)
#define SWT_SR_WSC_SHIFT (0U)
#define SWT_SR_WSC(x)    (((uint32_t)(((uint32_t)(x)) << SWT_SR_WSC_SHIFT)) & SWT_SR_WSC_MASK)

// S32K344_MC_RGM.h
#define MC_RGM_FES_SWT0_RST_MASK (0x40U)
