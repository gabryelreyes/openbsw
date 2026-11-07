/********************************************************************************
 * Copyright (c) 2026 Accenture
 *
 * This program and the accompanying materials are made available under the
 * terms of the Apache License Version 2.0 which is available at
 * https://www.apache.org/licenses/LICENSE-2.0
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/

#include "reset/softwareSystemReset.h"

#include <etl/infinite_loop.h>

#include <cstdio>

extern "C"
{
/**
 * SWT0_IRQn (42): first timeout of the SWT_0 watchdog, i.e. the safety cyclic did not service
 * it in time. Logs the event and resets the system right away instead of waiting for the
 * second timeout, which would reset the MCU without a message. printf is used because the
 * logger would not output anything before the reset; the terminal UART writes are polled.
 *
 * Not wrapped with the safety ISR hooks: the handler never returns and writes no data of the
 * safety code.
 */
void SWT0_IRQHandler()
{
    printf("SWT0 timeout\r\n");
    softwareSystemReset();
    etl::infinite_loop();
}

} // extern "C"
