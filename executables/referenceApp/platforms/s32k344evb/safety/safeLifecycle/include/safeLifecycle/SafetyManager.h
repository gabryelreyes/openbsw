/********************************************************************************
 * Copyright (c) 2025 Accenture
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

class SafetyManager
{
public:
    SafetyManager() = default;
    void init();
    void run();
    void shutdown();
    void cyclic();

#ifdef PLATFORM_SUPPORT_WATCHDOG
private:
    // The safe watchdog cyclic runs every WATCHDOG_CYCLIC_COUNTER-th safety cycle (80 ms with
    // the 10 ms cycle), which services the watchdog three times within its 250 ms timeout.
    static constexpr uint8_t WATCHDOG_CYCLIC_COUNTER = 8U;
    uint16_t _counter                                = 0U;
#endif
};

} // namespace safety
