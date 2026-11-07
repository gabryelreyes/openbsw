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

namespace safety
{
namespace safe_memory
{
/**
 * Cyclic memory checks, called from the SafetyManager with the protected RAM
 * unlocked: reports a disabled MPU through the mpuEnableMonitor and a
 * deviating region configuration through the mpuConfigMonitor.
 */
void cyclic();

} // namespace safe_memory
} // namespace safety
