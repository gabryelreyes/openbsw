/********************************************************************************
 * Copyright (c) 2026 Accenture
 *
 * This program and the accompanying materials are made available under the
 * terms of the Apache License Version 2.0 which is available at
 * https://www.apache.org/licenses/LICENSE-2.0
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/

// Fake of the Cortex-M7 core registers used by the safeMemory module. Takes the
// place of the platform mcu.h (CMSIS core_cm7.h) in the host test so that the
// register writes go to testable memory instead of the hardware.

#pragma once

#include <cstdint>

namespace fake
{
/**
 * ARMv7-M MPU register block. RBAR and RASR are banked by the region number
 * in RNR like in the hardware, and a write to RBAR with the VALID bit set
 * updates RNR with the REGION field (VALID itself reads as zero).
 */
struct MpuRegisters
{
    static constexpr uint32_t NUMBER_OF_REGIONS = 16U;

    struct BankedRegister
    {
        uint32_t value[NUMBER_OF_REGIONS];
        uint32_t* regionNumber;
        bool selectsRegion;

        operator uint32_t() const { return value[*regionNumber % NUMBER_OF_REGIONS]; }

        BankedRegister& operator=(uint32_t newValue)
        {
            if (selectsRegion && ((newValue & (1U << 4U)) != 0U))
            {
                *regionNumber = newValue & 0xFU;
                newValue &= ~(1U << 4U);
            }
            value[*regionNumber % NUMBER_OF_REGIONS] = newValue;
            return *this;
        }
    };

    uint32_t TYPE;
    uint32_t CTRL;
    uint32_t RNR;
    BankedRegister RBAR;
    BankedRegister RASR;

    MpuRegisters() { reset(); }

    void reset()
    {
        TYPE = NUMBER_OF_REGIONS << 8U;
        CTRL = 0U;
        RNR  = 0U;
        RBAR = BankedRegister{{}, &RNR, true};
        RASR = BankedRegister{{}, &RNR, false};
    }
};

struct ScbRegisters
{
    uint32_t SHCSR;
};

extern MpuRegisters mpu;
extern ScbRegisters scb;
} // namespace fake

#define MPU (&::fake::mpu)
#define SCB (&::fake::scb)

#define __DMB() ((void)0)
#define __DSB() ((void)0)
#define __ISB() ((void)0)

// Register field definitions as in CMSIS core_cm7.h
#define MPU_TYPE_DREGION_Pos      8U
#define MPU_TYPE_DREGION_Msk      (0xFFUL << MPU_TYPE_DREGION_Pos)
#define MPU_CTRL_PRIVDEFENA_Pos   2U
#define MPU_CTRL_PRIVDEFENA_Msk   (1UL << MPU_CTRL_PRIVDEFENA_Pos)
#define MPU_CTRL_HFNMIENA_Pos     1U
#define MPU_CTRL_HFNMIENA_Msk     (1UL << MPU_CTRL_HFNMIENA_Pos)
#define MPU_CTRL_ENABLE_Pos       0U
#define MPU_CTRL_ENABLE_Msk       (1UL)
#define MPU_RNR_REGION_Pos        0U
#define MPU_RNR_REGION_Msk        (0xFFUL)
#define MPU_RBAR_ADDR_Pos         5U
#define MPU_RBAR_ADDR_Msk         (0x7FFFFFFUL << MPU_RBAR_ADDR_Pos)
#define MPU_RBAR_VALID_Pos        4U
#define MPU_RBAR_VALID_Msk        (1UL << MPU_RBAR_VALID_Pos)
#define MPU_RBAR_REGION_Pos       0U
#define MPU_RBAR_REGION_Msk       (0xFUL)
#define MPU_RASR_XN_Pos           28U
#define MPU_RASR_XN_Msk           (1UL << MPU_RASR_XN_Pos)
#define MPU_RASR_AP_Pos           24U
#define MPU_RASR_AP_Msk           (0x7UL << MPU_RASR_AP_Pos)
#define MPU_RASR_TEX_Pos          19U
#define MPU_RASR_TEX_Msk          (0x7UL << MPU_RASR_TEX_Pos)
#define MPU_RASR_S_Pos            18U
#define MPU_RASR_S_Msk            (1UL << MPU_RASR_S_Pos)
#define MPU_RASR_C_Pos            17U
#define MPU_RASR_C_Msk            (1UL << MPU_RASR_C_Pos)
#define MPU_RASR_B_Pos            16U
#define MPU_RASR_B_Msk            (1UL << MPU_RASR_B_Pos)
#define MPU_RASR_SRD_Pos          8U
#define MPU_RASR_SRD_Msk          (0xFFUL << MPU_RASR_SRD_Pos)
#define MPU_RASR_SIZE_Pos         1U
#define MPU_RASR_SIZE_Msk         (0x1FUL << MPU_RASR_SIZE_Pos)
#define MPU_RASR_ENABLE_Pos       0U
#define MPU_RASR_ENABLE_Msk       (1UL)
#define SCB_SHCSR_MEMFAULTENA_Pos 16U
#define SCB_SHCSR_MEMFAULTENA_Msk (1UL << SCB_SHCSR_MEMFAULTENA_Pos)
