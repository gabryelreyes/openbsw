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

#include "fs26/Frame.h"
#include "fs26/Fs26Registers.h"
#include "fs26/ISpi.h"

#include <cstdint>
#include <vector>

namespace fs26
{
/**
 * Behavioural model of the FS26 behind an ISpi: a register file plus the
 * parts of the fail-safe state machine the driver depends on (INIT_FS
 * registers and their NOT twins, challenger watchdog with error and refresh
 * counters, fault error counter, FS0B release, GOTO_INIT, debug mode) and
 * fault injection for the link (transfer failures, corrupted CRCs, closed
 * window).
 */
class FakeSpi : public ISpi
{
public:
    static constexpr uint16_t DEFAULT_TOKEN = 0x5AB2U;
    static constexpr uint16_t CHALLENGER_DEVICE_ID
        = static_cast<uint16_t>(deviceId::FAM_ID_FS26 << deviceId::FAM_ID_SHIFT) | 0x06U;
    static constexpr uint16_t SIMPLE_DEVICE_ID
        = static_cast<uint16_t>(deviceId::FAM_ID_FS26 << deviceId::FAM_ID_SHIFT) | 0x02U;

    FakeSpi()
    {
        for (auto& r : regs)
        {
            r = 0U;
        }
        regs[reg::M_DEVICEID]      = CHALLENGER_DEVICE_ID;
        regs[reg::FS_I_WD_CFG]     = 0x4200U;
        regs[reg::FS_I_NOT_WD_CFG] = 0xBDFFU;
        regs[reg::FS_I_FSSM]       = 0x50C0U;
        regs[reg::FS_I_NOT_FSSM]   = 0xAF3FU;
        regs[reg::FS_WDW_DURATION] = 0x308BU;
        regs[reg::FS_WD_TOKEN]     = DEFAULT_TOKEN;
    }

    bool transfer(uint32_t const tx, uint32_t& rx) override
    {
        ++transfers;
        if (failTransfersRemaining > 0U)
        {
            --failTransfersRemaining;
            return false;
        }
        Request request{};
        uint16_t data = 0U;
        if (!parseRequest(tx, request))
        {
            ++badRequestCrcs;
            regs[reg::FS_DIAG_SAFETY1] |= diagSafety1::SPI_FS_CRC;
        }
        else
        {
            requests.push_back(request);
            data = readRegister(request.address);
            if (request.write)
            {
                writeRegister(request.address, request.data);
            }
        }
        uint32_t frame
            = (static_cast<uint32_t>(currentStatus()) << 24U) | (static_cast<uint32_t>(data) << 8U);
        frame |= crc8(frame);
        if (corruptDelay > 0U)
        {
            --corruptDelay;
        }
        else if (corruptResponsesRemaining > 0U)
        {
            --corruptResponsesRemaining;
            frame ^= 0xFFU;
        }
        rx = frame;
        return true;
    }

    // ---- model state -------------------------------------------------------

    uint16_t regs[0x80]; // indexed by the 7-bit frame address
    uint16_t fsState       = fsStates::INIT_FS;
    bool debugMode         = false;
    bool regCorrupt        = false;
    bool fs0bReleased      = false;
    uint8_t wdErrCnt       = 0U;
    uint8_t wdRfrCnt       = 0U;
    uint8_t fltErrCnt      = 1U; // starts at 1 after power-up
    uint8_t wdErrLimit     = 6U;
    uint8_t wdRfrLimit     = 6U;
    uint32_t goodRefreshes = 0U;
    uint32_t badRefreshes  = 0U;
    uint32_t gotoInits     = 0U;
    uint32_t releases      = 0U;

    // ---- fault injection ---------------------------------------------------

    uint32_t failTransfersRemaining    = 0U;
    uint32_t corruptResponsesRemaining = 0U;
    uint32_t corruptDelay              = 0U;    // responses left intact before corrupting
    bool windowClosed                  = false; // every refresh is a timing error
    bool ignoreGotoInit                = false; // GOTO_INIT does not change the state

    // ---- observation -------------------------------------------------------

    uint32_t transfers      = 0U;
    uint32_t badRequestCrcs = 0U;
    std::vector<Request> requests;

    uint16_t token() const { return regs[reg::FS_WD_TOKEN]; }

    void setDeviceId(uint16_t const id) { regs[reg::M_DEVICEID] = id; }

private:
    uint8_t currentStatus() const
    {
        uint8_t status = status::FS_EN;
        if (fsState == fsStates::NORMAL)
        {
            status |= status::M_AVAL;
        }
        if ((regs[reg::FS_DIAG_SAFETY1] & (diagSafety1::BAD_WD_DATA | diagSafety1::BAD_WD_TIMING))
            != 0U)
        {
            status |= status::FS_G;
        }
        if ((regs[reg::FS_DIAG_SAFETY1]
             & (diagSafety1::SPI_FS_CRC | diagSafety1::SPI_FS_REQ | diagSafety1::SPI_FS_CLK))
            != 0U)
        {
            status |= status::COM_G;
        }
        return status;
    }

    uint16_t readRegister(uint8_t const address) const
    {
        switch (address)
        {
            case reg::FS_STATES:
            {
                return (debugMode ? fsStates::DBG_MODE : 0U)
                       | (regCorrupt ? fsStates::REG_CORRUPT : 0U) | fsState;
            }
            case reg::FS_I_WD_CFG:
            {
                return (regs[address] & wdCfg::CONFIG_MASK)
                       | static_cast<uint16_t>(wdRfrCnt << wdCfg::WD_RFR_CNT_SHIFT) | wdErrCnt;
            }
            case reg::FS_I_FSSM:
            {
                return (regs[address] & fssm::CONFIG_MASK) | fltErrCnt;
            }
            case reg::FS_GRL_FLAGS:
            {
                uint16_t flags = 0U;
                if ((regs[reg::FS_DIAG_SAFETY1]
                     & (diagSafety1::BAD_WD_DATA | diagSafety1::BAD_WD_TIMING))
                    != 0U)
                {
                    flags |= grlFlags::FS_WD_G;
                }
                return flags;
            }
            case reg::FS_SAFE_IOS_1:
            {
                return (regs[address] & static_cast<uint16_t>(~safeIos1::FS0B_SNS))
                       | (fs0bReleased ? safeIos1::FS0B_SNS : 0U);
            }
            case reg::FS_WD_ANSWER:
            {
                return 0U; // write only
            }
            default:
            {
                return regs[address];
            }
        }
    }

    void writeRegister(uint8_t const address, uint16_t const data)
    {
        if (reg::isInitRegister(address) && (address != reg::FS_WDW_DURATION)
            && (address != reg::FS_NOT_WDW_DURATION) && (fsState != fsStates::INIT_FS))
        {
            regs[reg::FS_DIAG_SAFETY1] |= diagSafety1::SPI_FS_REQ;
            return;
        }
        switch (address)
        {
            case reg::M_DEVICEID:
            {
                break; // read only
            }
            case reg::FS_WD_ANSWER:
            {
                refresh(data);
                break;
            }
            case reg::FS_RELEASE_FS0B_FS1B:
            {
                ++releases;
                if ((!debugMode) && (fltErrCnt == 0U)
                    && (data == releaseKey(token(), release::FS0B_ONLY))
                    && (fsState == fsStates::SAFETY_OUTPUTS_NOT_RELEASED))
                {
                    fs0bReleased = true;
                    fsState      = fsStates::NORMAL;
                }
                break;
            }
            case reg::FS_SAFE_IOS_1:
            {
                if ((data & safeIos1::GOTO_INIT) != 0U)
                {
                    ++gotoInits;
                    if (!ignoreGotoInit)
                    {
                        fsState = fsStates::INIT_FS;
                    }
                }
                regs[address] &= static_cast<uint16_t>(~(data & safeIos1::RSTB_EVENT));
                break;
            }
            case reg::FS_DIAG_SAFETY1:
            {
                regs[address] &= static_cast<uint16_t>(~(data & diagSafety1::CLEARABLE_MASK));
                break;
            }
            case reg::FS_STATES:
            {
                if ((data & fsStates::EXIT_DBG_MODE) != 0U)
                {
                    debugMode = false;
                }
                if ((data & fsStates::REG_CORRUPT) != 0U)
                {
                    regCorrupt = false;
                }
                break;
            }
            default:
            {
                regs[address] = data;
                break;
            }
        }
    }

    void refresh(uint16_t const answer)
    {
        bool const good = (!windowClosed) && (answer == challengerAnswer(token()));
        if (good)
        {
            ++goodRefreshes;
            if (wdErrCnt > 0U)
            {
                --wdErrCnt;
            }
            ++wdRfrCnt;
            if (wdRfrCnt > wdRfrLimit)
            {
                wdRfrCnt = 0U;
                if (fltErrCnt > 0U)
                {
                    --fltErrCnt;
                }
            }
            regs[reg::FS_WD_TOKEN] = nextToken(token());
            if (fsState == fsStates::INIT_FS)
            {
                checkInitPairs();
                fsState = fsStates::SAFETY_OUTPUTS_NOT_RELEASED;
            }
        }
        else
        {
            ++badRefreshes;
            wdRfrCnt = 0U;
            wdErrCnt = static_cast<uint8_t>(wdErrCnt + 2U);
            regs[reg::FS_DIAG_SAFETY1]
                |= windowClosed ? diagSafety1::BAD_WD_TIMING : diagSafety1::BAD_WD_DATA;
        }
    }

    void checkInitPairs()
    {
        for (uint8_t address = reg::FS_I_OVUV_SAFE_REACTION1; address < reg::FS_NOT_WDW_DURATION;
             address         = static_cast<uint8_t>(address + 2U))
        {
            // Bit 7 of FS_I_SAFE_INPUTS is written 1 in both registers and
            // excluded from the check.
            uint16_t const mask = (address == reg::FS_I_SAFE_INPUTS) ? 0xFF7FU : 0xFFFFU;
            if (((regs[address] ^ regs[address + 1U]) & mask) != mask)
            {
                regCorrupt = true;
            }
        }
    }

    static uint16_t nextToken(uint16_t const token)
    {
        // 16-bit Fibonacci LFSR step, never 0
        uint16_t const feedback
            = ((token >> 15U) ^ (token >> 13U) ^ (token >> 12U) ^ (token >> 10U)) & 1U;
        uint16_t const next = static_cast<uint16_t>((token << 1U) | feedback);
        return (next == 0U) ? DEFAULT_TOKEN : next;
    }
};

} // namespace fs26
