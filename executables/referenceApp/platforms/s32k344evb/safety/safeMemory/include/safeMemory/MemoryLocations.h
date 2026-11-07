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
/**
 * Location of the MPU protected memory, taken from the linker script
 * (sections .mpu_bss and .safety_stack). Both regions are sized and aligned
 * to a power of two by the linker script, as the MPU requires.
 */
namespace memory_locations
{
/** Start address of the protected RAM (.mpu_bss, the safety libraries' data). */
uint32_t protectedRamStart();
/** Size of the protected RAM region in bytes. */
uint32_t protectedRamSize();
/** Start address of the safety task stack (.safety_stack). */
uint32_t safetyStackStart();
/** Size of the safety task stack region in bytes. */
uint32_t safetyStackSize();
} // namespace memory_locations
} // namespace safety
