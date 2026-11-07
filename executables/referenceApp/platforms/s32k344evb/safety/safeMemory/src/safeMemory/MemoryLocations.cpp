/********************************************************************************
 * Copyright (c) 2026 Accenture
 *
 * This program and the accompanying materials are made available under the
 * terms of the Apache License Version 2.0 which is available at
 * https://www.apache.org/licenses/LICENSE-2.0
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/

#include "safeMemory/MemoryLocations.h"

extern uint32_t const __MPU_BSS_START[];
extern uint32_t const __MPU_BSS_REGION_END[];
extern uint32_t const __SAFETY_STACK_START[];
extern uint32_t const __SAFETY_STACK_END[];

namespace safety
{
namespace memory_locations
{
uint32_t protectedRamStart() { return reinterpret_cast<uintptr_t>(__MPU_BSS_START); }

uint32_t protectedRamSize()
{
    return reinterpret_cast<uintptr_t>(__MPU_BSS_REGION_END)
           - reinterpret_cast<uintptr_t>(__MPU_BSS_START);
}

uint32_t safetyStackStart() { return reinterpret_cast<uintptr_t>(__SAFETY_STACK_START); }

uint32_t safetyStackSize()
{
    return reinterpret_cast<uintptr_t>(__SAFETY_STACK_END)
           - reinterpret_cast<uintptr_t>(__SAFETY_STACK_START);
}
} // namespace memory_locations
} // namespace safety
