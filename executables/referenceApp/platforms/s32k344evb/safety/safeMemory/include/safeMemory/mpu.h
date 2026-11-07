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

#include <mcu/mcu.h>

#include <cstdint>

namespace safety
{
/**
 * Register model of the ARMv7-M (PMSAv7) memory protection unit of the
 * Cortex-M7 core. The region registers RBAR and RASR are banked by the region
 * number in RNR, so every access selects the region first. RNR is global
 * state: callers must hold the interrupt lock around any access.
 *
 * The region base address must be a multiple of the region size, which is
 * 2^(SIZE + 1) bytes.
 */
namespace mpu
{
/** Access permission encodings of the RASR AP field. */
enum class AccessPermission : uint32_t
{
    /** no access for privileged and unprivileged code */
    NO_ACCESS                       = 0U,
    /** read/write for privileged code, no access for unprivileged code */
    PRIVILEGED_READ_WRITE           = 1U,
    /** read/write for privileged code, read only for unprivileged code */
    PRIVILEGED_READ_WRITE_USER_READ = 2U,
    /** read/write for privileged and unprivileged code */
    FULL_ACCESS                     = 3U,
    /** read only for privileged code, no access for unprivileged code */
    PRIVILEGED_READ                 = 5U,
    /** read only for privileged and unprivileged code */
    READ_ONLY                       = 6U
};

/** Memory type and cache attributes of a region (RASR TEX, S, C and B). */
struct MemoryAttributes
{
    uint32_t typeExtension;
    bool shareable;
    bool cacheable;
    bool bufferable;
};

/**
 * Normal memory, write back, write allocate: the attributes of the system
 * SRAM in the default memory map of the Cortex-M7 (not shareable: a shareable
 * normal region is not cached by this core).
 */
constexpr MemoryAttributes NORMAL_WRITE_BACK_WRITE_ALLOCATE{1U, false, true, true};

/** Base address register value selecting \p region at \p baseAddress. */
constexpr uint32_t baseAddressRegister(uint32_t const baseAddress, uint8_t const region)
{
    return (baseAddress & MPU_RBAR_ADDR_Msk) | MPU_RBAR_VALID_Msk
           | (static_cast<uint32_t>(region) & MPU_RBAR_REGION_Msk);
}

/**
 * Base address register value as read back from the hardware: VALID always
 * reads as zero.
 */
constexpr uint32_t baseAddressRegisterReadback(uint32_t const baseAddressRegister)
{
    return baseAddressRegister & ~MPU_RBAR_VALID_Msk;
}

/**
 * Smallest RASR SIZE field whose region (2^(SIZE + 1) bytes) covers
 * \p sizeInBytes. Rounding up makes a size mismatch cover too much, which
 * faults loudly, rather than too little.
 */
constexpr uint32_t sizeField(uint32_t const sizeInBytes)
{
    uint32_t field = 4U; // 32 bytes, the smallest region
    while (((2U << field) < sizeInBytes) && (field < 31U))
    {
        ++field;
    }
    return field;
}

/** Attribute and size register value of an enabled region. */
constexpr uint32_t attributeRegister(
    bool const executeNever,
    AccessPermission const accessPermission,
    MemoryAttributes const& attributes,
    uint8_t const subregionDisable,
    uint32_t const sizeInBytes)
{
    return (executeNever ? MPU_RASR_XN_Msk : 0U)
           | ((static_cast<uint32_t>(accessPermission) << MPU_RASR_AP_Pos) & MPU_RASR_AP_Msk)
           | ((attributes.typeExtension << MPU_RASR_TEX_Pos) & MPU_RASR_TEX_Msk)
           | (attributes.shareable ? MPU_RASR_S_Msk : 0U)
           | (attributes.cacheable ? MPU_RASR_C_Msk : 0U)
           | (attributes.bufferable ? MPU_RASR_B_Msk : 0U)
           | ((static_cast<uint32_t>(subregionDisable) << MPU_RASR_SRD_Pos) & MPU_RASR_SRD_Msk)
           | ((sizeField(sizeInBytes) << MPU_RASR_SIZE_Pos) & MPU_RASR_SIZE_Msk)
           | MPU_RASR_ENABLE_Msk;
}

/** Region size in bytes encoded in \p attributeRegister. */
constexpr uint32_t regionSize(uint32_t const attributeRegister)
{
    return 2U << ((attributeRegister & MPU_RASR_SIZE_Msk) >> MPU_RASR_SIZE_Pos);
}

/**
 * \return true if the base address in \p baseAddressRegister is a multiple of
 * the region size in \p attributeRegister, as the MPU requires
 */
constexpr bool isAligned(uint32_t const baseAddressRegister, uint32_t const attributeRegister)
{
    return ((baseAddressRegister & MPU_RBAR_ADDR_Msk) & (regionSize(attributeRegister) - 1U)) == 0U;
}

/** Attribute register value \p attributeRegister with the AP field replaced. */
constexpr uint32_t
withAccessPermission(uint32_t const attributeRegister, AccessPermission const accessPermission)
{
    return (attributeRegister & ~MPU_RASR_AP_Msk)
           | ((static_cast<uint32_t>(accessPermission) << MPU_RASR_AP_Pos) & MPU_RASR_AP_Msk);
}

/** Number of data regions supported by this core. */
inline uint8_t regionCount()
{
    return static_cast<uint8_t>((MPU->TYPE & MPU_TYPE_DREGION_Msk) >> MPU_TYPE_DREGION_Pos);
}

/** Switches the MPU off, the default memory map applies to every access. */
inline void globalDisable()
{
    __DMB();
    MPU->CTRL = 0U;
    __DSB();
    __ISB();
}

/**
 * Switches the MPU on. Privileged accesses outside the configured regions
 * use the default memory map (PRIVDEFENA); the MPU stays off for the
 * HardFault and NMI handlers (HFNMIENA = 0) so they can always run.
 */
inline void globalEnable()
{
    MPU->CTRL = MPU_CTRL_ENABLE_Msk | MPU_CTRL_PRIVDEFENA_Msk;
    __DSB();
    __ISB();
}

/** Raw control register, the context of the enable monitor. */
inline uint32_t control() { return MPU->CTRL; }

/** \return true if the control register holds exactly the globalEnable() state */
inline bool isGlobalEnabled()
{
    constexpr uint32_t mask = MPU_CTRL_ENABLE_Msk | MPU_CTRL_HFNMIENA_Msk | MPU_CTRL_PRIVDEFENA_Msk;
    return (MPU->CTRL & mask) == (MPU_CTRL_ENABLE_Msk | MPU_CTRL_PRIVDEFENA_Msk);
}

/** Routes MPU violations to the MemManage handler instead of the hard fault. */
inline void enableMemManageFault() { SCB->SHCSR |= SCB_SHCSR_MEMFAULTENA_Msk; }

inline bool isMemManageFaultEnabled() { return (SCB->SHCSR & SCB_SHCSR_MEMFAULTENA_Msk) != 0U; }

inline void setRegion(
    uint8_t const region, uint32_t const baseAddressRegister, uint32_t const attributeRegister)
{
    MPU->RNR  = region;
    MPU->RBAR = baseAddressRegister;
    MPU->RASR = attributeRegister;
    __DSB();
    __ISB();
}

/** Disables \p region (RASR = 0). */
inline void clearRegion(uint8_t const region)
{
    MPU->RNR  = region;
    MPU->RASR = 0U;
    __DSB();
    __ISB();
}

inline uint32_t getBaseAddressRegister(uint8_t const region)
{
    MPU->RNR = region;
    return MPU->RBAR;
}

inline uint32_t getAttributeRegister(uint8_t const region)
{
    MPU->RNR = region;
    return MPU->RASR;
}

/** Replaces only the AP field of \p region, size and attributes stay. */
inline void setAccessPermission(uint8_t const region, AccessPermission const accessPermission)
{
    MPU->RNR  = region;
    MPU->RASR = withAccessPermission(MPU->RASR, accessPermission);
    __DSB();
    __ISB();
}

inline AccessPermission getAccessPermission(uint8_t const region)
{
    MPU->RNR = region;
    return static_cast<AccessPermission>((MPU->RASR & MPU_RASR_AP_Msk) >> MPU_RASR_AP_Pos);
}

} // namespace mpu
} // namespace safety
