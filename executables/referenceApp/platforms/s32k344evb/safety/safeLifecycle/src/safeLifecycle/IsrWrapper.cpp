/********************************************************************************
 * Copyright (c) 2026 Accenture
 *
 * This program and the accompanying materials are made available under the
 * terms of the Apache License Version 2.0 which is available at
 * https://www.apache.org/licenses/LICENSE-2.0
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/

#include "safeLifecycle/IsrWrapper.h"

/* ISRs that may interrupt the safety task are wrapped with the MPU hooks,
 * which close the protected RAM and the safety stack while the ISR runs.
 * The vector table (main/src/bsp/startUp.S) points at the Safe_ symbols
 * when PLATFORM_SUPPORT_MPU is set. */
extern "C"
{
SAFE_ISR(CAN0_ORed_0_31_MB_IRQHandler);
}
