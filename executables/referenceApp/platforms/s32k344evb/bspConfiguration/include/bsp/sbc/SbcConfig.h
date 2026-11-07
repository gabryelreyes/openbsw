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

#include "bsp/Lpspi.h"
#include "fs26/Fs26Watchdog.h"

/* FS26 safety system basis chip of the S32K3X4EVB-T172 (U12) on LPSPI0 with
 * chip select PCS0: PTB0 = CSB, PTC8 = SCLK, PTB1 = MOSI, PTC9 = MISO. The
 * FS26 RSTB output drives the MCU RESET_B line directly, FS0B/FS1B/INTB go
 * to PTD23/PTD24/PTC28 and are not used by the BSP. LPSPI0 runs from
 * AIPS_PLAT_CLK (80 MHz, see bspClock). */
#define SBC_SPI_INSTANCE IP_LPSPI_0
#define SBC_SPI_CLOCK_HZ 80000000U
#define SBC_SPI_SCK_HZ   5000000U
#define SBC_SPI_PCS      0U

namespace bsp
{
/**
 * The FS26 starts in debug mode with the default jumper setting of the board
 * (J1 1-2, J5 1-2): the watchdog window is not enforced and FS0B stays low.
 * This is the development configuration; the debugger may halt the core at
 * any time. A release build must leave debug mode, either by setting this
 * constant (the driver writes FS_STATES.EXIT_DBG_MODE at init) or by opening
 * J1 at the next power-up. With the window enforced a halted core is reset
 * by the FS26 through RSTB within the watchdog period.
 *
 * Before enabling this on a build, verify the boot timing: the first refresh
 * in StaticBsp::init() closes INIT_FS and starts the 16 ms window, and the
 * next refresh only comes from the safety task once lifecycle level 1 runs.
 * That gap must fit the open part of the window (or the first refresh has to
 * move into the safety cycle, which the 256 ms INIT_FS window allows). An
 * MCU-only reset that bypasses the orderly shutdown leaves the window
 * running while the MCU boots and ends in FS26 resets after its error limit.
 */
constexpr bool SBC_EXIT_DEBUG_MODE = false;

/**
 * Configures the SIUL2 pin multiplexing of the FS26 SPI lines.
 * Implemented by the board configuration.
 */
void sbcConfigureSpiPins();

/** LPSPI configuration for the FS26 link. */
Lpspi::Config sbcSpiConfig();

/** INIT_FS register values of the FS26 for this board. */
extern ::fs26::Fs26Watchdog::InitConfig const SBC_INIT_CONFIG;

/** Driver configuration of the FS26 watchdog for this board. */
extern ::fs26::Fs26Watchdog::Config const SBC_WATCHDOG_CONFIG;

} // namespace bsp
