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

namespace safety
{
namespace bsp
{
/**
 * Driver of the S32K3xx software watchdog SWT_0 (the watchdog of the Cortex-M7_0 core).
 *
 * The counter runs from the 32 kHz SIRC and counts the timeout down. It is serviced with the
 * fixed sequence 0xA602, 0xB480 in SR. The configuration is protected with the soft lock while
 * the watchdog runs; the hard lock is never set, so the watchdog can be reconfigured and
 * disabled by software (e.g. before an orderly reset).
 *
 * Note: every static of this class lands in the protected RAM of the safety code when the
 * memory protection is enabled: statics are zero initialized and written only by
 * serviceWatchdog(), which is called from the safety cyclic with the protected RAM unlocked.
 */
class Watchdog
{
public:
    // [PUBLIC_API_BEGIN]
    /**
     * Default constructor (disables the watchdog)
     */
    Watchdog() { disableWatchdog(); }

    /**
     * Constructor (starts the watchdog)
     * \param[in] timeout Watchdog timeout in milliseconds
     * \param[in] clockSpeed Speed of the SWT counter clock in hertz
     */
    explicit Watchdog(uint32_t const timeout, uint32_t const clockSpeed = DEFAULT_CLOCK_SPEED)
    {
        enableWatchdog(timeout, false, clockSpeed);
    }

    /**
     * Configures and enables the watchdog and reloads its counter.
     * \param[in] timeout Watchdog timeout in milliseconds
     * \param[in] interruptActive true: the first timeout raises the SWT0 interrupt and the
     *            second consecutive timeout resets the MCU. false: the first timeout resets the
     *            MCU.
     * \param[in] clockSpeed Speed of the SWT counter clock in hertz
     */
    static void enableWatchdog(
        uint32_t const timeout,
        bool const interruptActive = false,
        uint32_t const clockSpeed  = DEFAULT_CLOCK_SPEED);
    /**
     * Disables the watchdog and its interrupt.
     */
    static void disableWatchdog();
    /**
     * Services the watchdog
     */
    static void serviceWatchdog();
    /**
     * Check that the configuration of the watchdog as set when enabled has not been changed
     * \param[in] timeout Watchdog timeout in milliseconds
     * \param[in] clockSpeed Speed of the SWT counter clock in hertz
     */
    static bool checkWatchdogConfiguration(
        uint32_t const timeout, uint32_t const clockSpeed = DEFAULT_CLOCK_SPEED);
    /**
     * Returns the number of times the watchdog has been serviced
     */
    static uint32_t getWatchdogServiceCounter();
    /**
     * Returns true if the reset status of the MC_RGM reports a reset by the SWT_0 watchdog
     * since the flag was last cleared (or since the last power-on reset).
     */
    static bool isResetFromWatchdog();
    /**
     * Clears the SWT_0 watchdog reset flag in the MC_RGM reset status.
     */
    static void clearResetFlag();
    // [PUBLIC_API_END]
    /**
     * Default timeout in milliseconds
     */
    static constexpr uint32_t DEFAULT_TIMEOUT     = 250U;
    /**
     * Default clock speed in hertz (SIRC, the counter clock of the SWT)
     */
    static constexpr uint32_t DEFAULT_CLOCK_SPEED = 32000U;

private:
    static uint32_t watchdogServiceCounter;

    static uint32_t timeoutValue(uint32_t timeout, uint32_t clockSpeed);
    static uint32_t controlValue(bool interruptActive);
    static void unlock();
    static void reload();
};

} // namespace bsp
} // namespace safety
