/********************************************************************************
 * Copyright (c) 2026 Accenture
 *
 * This program and the accompanying materials are made available under the
 * terms of the Apache License Version 2.0 which is available at
 * https://www.apache.org/licenses/LICENSE-2.0
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/

#include "bsp/sbc/SbcConfig.h"

#include "fs26/Fs26Registers.h"
#include "mcu/mcu.h"

namespace bsp
{
using ::fs26::Fs26Watchdog;

void sbcConfigureSpiPins()
{
    // PTB0 = LPSPI0_PCS0: source signal select ALT3, output buffer enable
    IP_SIUL2->MSCR[32]  = SIUL2_MSCR_OBE_MASK | 3U;
    // PTB1 = LPSPI0_SOUT: ALT3, output
    IP_SIUL2->MSCR[33]  = SIUL2_MSCR_OBE_MASK | 3U;
    // PTC8 = LPSPI0_SCK: ALT6, output
    IP_SIUL2->MSCR[72]  = SIUL2_MSCR_OBE_MASK | 6U;
    // PTC9 = LPSPI0_SIN: input buffer enable ...
    IP_SIUL2->MSCR[73]  = SIUL2_MSCR_IBE_MASK;
    // ... and route pad PTC9 to the LPSPI0 receiver (IMCR #742 = index 230,
    // source select 2; see the S32K344 IO signal description table)
    IP_SIUL2->IMCR[230] = 2U;
}

Lpspi::Config sbcSpiConfig()
{
    Lpspi::Config config{};
    config.instance          = SBC_SPI_INSTANCE;
    config.functionalClockHz = SBC_SPI_CLOCK_HZ;
    config.sckHz             = SBC_SPI_SCK_HZ;
    config.pcs               = SBC_SPI_PCS;
    // FS26: SCLK idles low, MOSI is latched on the falling edge (mode 1),
    // MSB first, 32 clocks per chip select assertion.
    config.cpol              = false;
    config.cpha              = true;
    config.frameBits         = 32U;
    // FS26 timing: chip select to first clock edge and last clock edge to
    // chip select release at least 70 ns / 90 ns, chip select high between
    // frames at least 500 ns.
    config.pcsToSckNs        = 100U;
    config.sckToPcsNs        = 100U;
    config.pcsIdleNs         = 1000U;
    return config;
}

/*
 * INIT_FS registers. Each is written with its NOT twin at the next address;
 * the FS26 compares the pairs when INIT_FS is closed. The read-back masks
 * exclude the read-only counter bits.
 *
 * - FS_I_OVUV_SAFE_REACTION1/2: no reaction on over/under voltage of any
 *   rail. The rails supply the MCU itself; the regulator diagnostics stay
 *   readable through the flags.
 * - FS_I_SAFE_INPUTS: FCCU and error monitor inputs not monitored (the
 *   FCCU error pins are not driven by the MCU). Bit 7 is written 1 in both
 *   the register and its twin as required by the application note.
 * - FS_I_FSSM: fault error counter limit 6 with FS0B as intermediate
 *   reaction, RSTB low for 10 ms, backup safety paths for FS0B and FS1B,
 *   clock monitoring on, 8 s RSTB timer on (reset default without the
 *   counter bits).
 * - FS_I_WD_CFG: watchdog error counter limit 6, refresh counter limit 6,
 *   reaction RSTB and FS0B (reset default).
 * - FS_WDW_DURATION: 16 ms window with the first 37.5 % closed (6 ms), so the
 *   10 ms refresh from the safety cycle has 4 ms early and 6 ms late margin;
 *   recovery window at the reset default.
 */
Fs26Watchdog::InitConfig const SBC_INIT_CONFIG = {{
    {::fs26::reg::FS_I_OVUV_SAFE_REACTION1, 0x0000U, 0xFFFFU, 0xFFFFU},
    {::fs26::reg::FS_I_OVUV_SAFE_REACTION2, 0x0000U, 0xFFFFU, 0xFFFFU},
    {::fs26::reg::FS_I_SAFE_INPUTS, 0x0080U, 0xFFFFU, 0xFF7FU},
    {::fs26::reg::FS_I_FSSM, 0x50C0U, 0xAF3FU, ::fs26::fssm::CONFIG_MASK},
    {::fs26::reg::FS_I_WD_CFG, 0x4200U, 0xBDFFU, ::fs26::wdCfg::CONFIG_MASK},
    {::fs26::reg::FS_WDW_DURATION, 0x804BU, 0x7FB4U, 0xFFFFU},
}};

/*
 * FS0B drives nothing on the EVB and is released automatically once the
 * fault error counter is zero, which takes WD_RFR_LIMIT + 1 = 7 good
 * refreshes. Three consecutive failed refreshes (SPI link lost) end in
 * FAILED; the device counters are read every 10th refresh (100 ms).
 */
Fs26Watchdog::Config const SBC_WATCHDOG_CONFIG = {SBC_EXIT_DEBUG_MODE, true, 7U, 3U, 10U};

} // namespace bsp
