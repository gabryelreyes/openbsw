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
 * Register addresses and bit definitions of the NXP FS26 safety system basis
 * chip, limited to what the watchdog driver and the console command use.
 *
 * Addresses are the 7-bit values of the register map: bit 6 selects the
 * fail-safe register space (0x40..0x59), the main register space is
 * 0x00..0x19. Only the public register names are reproduced here; consult the
 * FS26 data sheet and the application note AN14492 for the full maps.
 */
namespace fs26
{
namespace reg
{
// Main register space
constexpr uint8_t M_DEVICEID = 0x00U;
constexpr uint8_t M_STATUS   = 0x02U;
constexpr uint8_t M_COM_FLG  = 0x0BU;
constexpr uint8_t MAIN_LAST  = 0x19U;

// Fail-safe register space
constexpr uint8_t FAIL_SAFE_SPACE              = 0x40U;
constexpr uint8_t FS_GRL_FLAGS                 = 0x40U;
constexpr uint8_t FS_I_OVUV_SAFE_REACTION1     = 0x41U;
constexpr uint8_t FS_I_NOT_OVUV_SAFE_REACTION1 = 0x42U;
constexpr uint8_t FS_I_OVUV_SAFE_REACTION2     = 0x43U;
constexpr uint8_t FS_I_NOT_OVUV_SAFE_REACTION2 = 0x44U;
constexpr uint8_t FS_I_WD_CFG                  = 0x45U;
constexpr uint8_t FS_I_NOT_WD_CFG              = 0x46U;
constexpr uint8_t FS_I_SAFE_INPUTS             = 0x47U;
constexpr uint8_t FS_I_NOT_SAFE_INPUTS         = 0x48U;
constexpr uint8_t FS_I_FSSM                    = 0x49U;
constexpr uint8_t FS_I_NOT_FSSM                = 0x4AU;
constexpr uint8_t FS_WDW_DURATION              = 0x4BU;
constexpr uint8_t FS_NOT_WDW_DURATION          = 0x4CU;
constexpr uint8_t FS_WD_ANSWER                 = 0x4DU;
constexpr uint8_t FS_WD_TOKEN                  = 0x4EU;
constexpr uint8_t FS_RELEASE_FS0B_FS1B         = 0x51U;
constexpr uint8_t FS_SAFE_IOS_1                = 0x52U;
constexpr uint8_t FS_DIAG_SAFETY1              = 0x54U;
constexpr uint8_t FS_INTB_MASK                 = 0x56U;
constexpr uint8_t FS_STATES                    = 0x57U;
constexpr uint8_t FAIL_SAFE_LAST               = 0x59U;

/** The INIT_FS registers (FS_I_*) and the window duration are only writable in INIT_FS. */
constexpr bool isInitRegister(uint8_t const address)
{
    return (address >= FS_I_OVUV_SAFE_REACTION1) && (address <= FS_NOT_WDW_DURATION);
}

constexpr bool isValidAddress(uint8_t const address)
{
    return (address <= MAIN_LAST) || ((address >= FAIL_SAFE_SPACE) && (address <= FAIL_SAFE_LAST));
}
} // namespace reg

/** Status bits returned in the upper byte of every response frame. */
namespace status
{
constexpr uint8_t M_AVAL = 0x80U; // main state machine in normal mode
constexpr uint8_t FS_EN  = 0x40U; // fail-safe state machine available
constexpr uint8_t FS_G   = 0x20U; // any fail-safe flag
constexpr uint8_t COM_G  = 0x10U; // SPI communication error flag
constexpr uint8_t WIO_G  = 0x08U;
constexpr uint8_t VSUP_G = 0x04U;
constexpr uint8_t REG_G  = 0x02U;
constexpr uint8_t TSD_G  = 0x01U;
} // namespace status

namespace deviceId
{
constexpr uint16_t DEV_ID_MASK  = 0x003FU;
constexpr uint16_t FAM_ID_MASK  = 0x03C0U;
constexpr uint16_t FAM_ID_SHIFT = 6U;
constexpr uint16_t FAM_ID_FS26  = 0x7U;

/**
 * Device IDs of the ASIL D variants, which implement the challenger watchdog
 * (FS26 data sheet, device identification table). The remaining IDs are
 * ASIL B variants with the simple watchdog.
 */
constexpr bool isChallenger(uint8_t const devId)
{
    return ((devId >= 0x05U) && (devId <= 0x08U)) || ((devId >= 0x0DU) && (devId <= 0x10U))
           || ((devId >= 0x15U) && (devId <= 0x18U)) || ((devId >= 0x1DU) && (devId <= 0x20U))
           || (devId == 0x22U);
}
} // namespace deviceId

namespace fsStates
{
constexpr uint16_t EXIT_DBG_MODE = 0x4000U; // write 1 to leave debug mode
constexpr uint16_t DBG_MODE      = 0x2000U; // device started in debug mode
constexpr uint16_t OTP_CORRUPT   = 0x1000U;
constexpr uint16_t REG_CORRUPT   = 0x0800U; // INIT register / NOT twin mismatch
constexpr uint16_t STATE_MASK    = 0x001FU;

constexpr uint16_t DEBUG_ENTRY                 = 0x04U;
constexpr uint16_t ENABLE_MONITORING           = 0x06U;
constexpr uint16_t RSTB_RELEASE                = 0x08U;
constexpr uint16_t INIT_FS                     = 0x09U;
constexpr uint16_t SAFETY_OUTPUTS_NOT_RELEASED = 0x0AU;
constexpr uint16_t NORMAL                      = 0x0BU;
} // namespace fsStates

namespace wdCfg
{
constexpr uint16_t WD_ERR_LIMIT_MASK   = 0xC000U;
constexpr uint16_t WD_RFR_LIMIT_MASK   = 0x1800U;
constexpr uint16_t WD_FS_REACTION_MASK = 0x0300U;
constexpr uint16_t WD_RFR_CNT_MASK     = 0x0070U; // read only
constexpr uint16_t WD_RFR_CNT_SHIFT    = 4U;
constexpr uint16_t WD_ERR_CNT_MASK     = 0x000FU; // read only
/** The writable configuration bits; the counters are read only. */
constexpr uint16_t CONFIG_MASK         = 0xFF80U;
} // namespace wdCfg

namespace fssm
{
constexpr uint16_t FLT_ERR_CNT_MASK = 0x000FU; // read only
/** The writable configuration bits; the fault error counter is read only. */
constexpr uint16_t CONFIG_MASK      = 0xFFF0U;
} // namespace fssm

namespace safeIos1
{
constexpr uint16_t RSTB_EVENT = 0x1000U; // write 1 to clear
constexpr uint16_t FS0B_SNS   = 0x0100U; // FS0B pin sensed high (released)
constexpr uint16_t FS1B_SNS   = 0x0010U;
constexpr uint16_t GOTO_INIT  = 0x0002U; // self clearing: back to INIT_FS
} // namespace safeIos1

namespace diagSafety1
{
constexpr uint16_t BAD_WD_DATA    = 0x0400U;
constexpr uint16_t BAD_WD_TIMING  = 0x0200U;
constexpr uint16_t SPI_FS_CLK     = 0x0020U;
constexpr uint16_t SPI_FS_REQ     = 0x0010U;
constexpr uint16_t SPI_FS_CRC     = 0x0008U;
/** All write-1-to-clear flags of the register. */
constexpr uint16_t CLEARABLE_MASK = BAD_WD_DATA | BAD_WD_TIMING | SPI_FS_CLK | SPI_FS_REQ
                                    | SPI_FS_CRC | 0x0004U; // + FS_OSC_DRIFT
} // namespace diagSafety1

namespace grlFlags
{
constexpr uint16_t FS_COM_G = 0x8000U;
constexpr uint16_t FS_WD_G  = 0x4000U;
} // namespace grlFlags

namespace release
{
constexpr uint16_t FS0B_ONLY = 0x6000U; // selector 011 in bits 15:13
constexpr uint16_t FS1B_ONLY = 0xC000U; // selector 110
constexpr uint16_t BOTH      = 0xA000U; // selector 101
constexpr uint16_t KEY_MASK  = 0x1FFFU;
} // namespace release

} // namespace fs26
