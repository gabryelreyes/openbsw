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

#include "fs26/Fs26Device.h"
#include "fs26/ISpi.h"

#include <cstddef>
#include <cstdint>

namespace fs26
{
/**
 * Challenger watchdog of the FS26 on top of Fs26Device.
 *
 * The class holds the state machine only; all timing is external. The board
 * calls init() once at boot, refresh() from its safety cycle at the rate the
 * configured watchdog window requires and prepareReset() before an orderly
 * reset. The class never sleeps and never reads a clock.
 *
 * init() handles the three ways the FS26 can be found at boot:
 * - INIT_FS (power-up or after prepareReset()): the INIT_FS registers are
 *   written with their NOT twins and the window is closed with the first
 *   refresh;
 * - otherwise (MCU-only reset, the FS26 kept its locked configuration): the
 *   configuration is read back and compared, then refreshed once;
 * - in debug mode the device reports DBG_MODE in FS_STATES and ignores the
 *   window; the same code runs and the state is reported as DEBUG.
 */
class Fs26Watchdog
{
public:
    enum class State : uint8_t
    {
        UNINIT,
        NORMAL,   // refreshing, window enforced by the FS26
        DEBUG,    // refreshing, FS26 in debug mode (window not enforced)
        DEGRADED, // refreshing, but the configuration or the answers are not accepted
        FAILED    // not refreshing (see FailReason)
    };

    enum class FailReason : uint8_t
    {
        NONE,
        SPI_LINK,           // no valid response at init
        UNSUPPORTED_DEVICE, // not an FS26 with the challenger watchdog
        REFRESH             // consecutive refresh failures
    };

    /** One INIT_FS register with its NOT twin at the next address. */
    struct InitRegister
    {
        uint8_t address;
        uint16_t value;
        uint16_t notValue;
        uint16_t readMask; // bits compared on read-back (read-only counters excluded)
    };

    static constexpr size_t NUMBER_OF_INIT_REGISTERS = 6U;

    struct InitConfig
    {
        InitRegister registers[NUMBER_OF_INIT_REGISTERS];
    };

    struct Config
    {
        /**
         * Leave debug mode at init (FS_STATES.EXIT_DBG_MODE): the window is
         * enforced from then on, so a halted core gets reset by the FS26.
         */
        bool exitDebugMode;
        /** Release FS0B once the fault error counter has reached 0. */
        bool releaseFs0b;
        /** Good refreshes required before the release is attempted (WD_RFR_LIMIT + 1). */
        uint8_t goodRefreshesBeforeRelease;
        /** Consecutive failed refreshes after which the state becomes FAILED (0: the first). */
        uint8_t maxConsecutiveFailures;
        /** Refreshes between two reads of the device counters and flags (0: every refresh). */
        uint8_t checkInterval;
    };

    struct Diagnostics
    {
        State state;
        FailReason failReason;
        uint16_t deviceId;
        bool debugMode;      // FS_STATES.DBG_MODE at init
        bool initFsSeen;     // device was in INIT_FS at init
        bool configMismatch; // read-back or REG_CORRUPT mismatch
        bool fs0bReleased;   // FS0B sensed high after the release command
        bool resetPrepared;  // prepareReset() was called, refreshes stopped
        bool gotoInitDone;   // prepareReset() saw the device back in INIT_FS
        uint16_t fsStatesAtInit;
        uint16_t fsStates; // last read of FS_STATES
        uint32_t refreshes;
        uint32_t failedRefreshes;
        uint32_t retries;
        uint8_t consecutiveFailures;
        uint8_t wdErrorCounter;    // FS_I_WD_CFG.WD_ERR_CNT at the last check
        uint8_t wdRefreshCounter;  // FS_I_WD_CFG.WD_RFR_CNT at the last check
        uint8_t faultErrorCounter; // FS_I_FSSM.FLT_ERR_CNT at the last check
        uint32_t badWdData;        // checks that found BAD_WD_DATA set
        uint32_t badWdTiming;      // checks that found BAD_WD_TIMING set
        uint32_t checks;
    };

    explicit Fs26Watchdog(ISpi& spi);

    /**
     * Identifies the device, configures it (if in INIT_FS) or verifies its
     * configuration and performs the first refresh.
     * \return true if the watchdog is running afterwards (NORMAL, DEBUG or DEGRADED)
     */
    bool init(InitConfig const& initConfig, Config const& config);

    /**
     * One watchdog refresh: read the token, write the answer. A failed token
     * read is retried once. Every checkInterval refreshes the device counters
     * and fault flags are read.
     * \return false if the refresh failed or the watchdog is not running
     */
    bool refresh();

    /**
     * Returns the device to INIT_FS before an orderly reset so the next boot
     * finds it there and can configure it again: one refresh, GOTO_INIT, then
     * a bounded poll of FS_STATES. Refreshes are no-ops afterwards.
     * May be called from a context other than refresh() only if that
     * context cannot interrupt a running refresh() (lower priority); the
     * state is not otherwise protected.
     * \return true if the device reported INIT_FS
     */
    bool prepareReset();

    State getState() const { return _diag.state; }

    Diagnostics const& getDiagnostics() const { return _diag; }

    Fs26Device& getDevice() { return _device; }

    Fs26Device const& getDevice() const { return _device; }

    static char const* toString(State state);
    static char const* toString(FailReason reason);

private:
    static constexpr uint32_t GOTO_INIT_POLLS = 20U;

    bool doRefresh();
    bool verifyConfig(InitConfig const& initConfig);
    void clearDiagnosticFlags();
    void check();
    void releaseFs0b();
    void fail(FailReason reason);

    Fs26Device _device;
    Config _config;
    Diagnostics _diag;
    uint8_t _refreshesSinceCheck;
    uint32_t _failedAtLastCheck;
    uint32_t _goodRefreshes;
};

} // namespace fs26
