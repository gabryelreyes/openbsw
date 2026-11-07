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
#include "fs26/Fs26Watchdog.h"
#include "fs26/ISpi.h"
#include "util/command/GroupCommand.h"

namespace fs26
{
/**
 * Console command group "fs26": device identification, watchdog state and
 * statistics, raw register access. The register accesses use a device
 * instance of their own on the shared link so they do not disturb the
 * statistics of the watchdog; the link itself must serialize the frames of
 * the two users.
 */
class Fs26Command : public ::util::command::GroupCommand
{
public:
    Fs26Command(Fs26Watchdog const& watchdog, ISpi& spi);

protected:
    DECLARE_COMMAND_GROUP_GET_INFO
    void executeCommand(::util::command::CommandContext& context, uint8_t idx) override;

private:
    static char const* stateName(Fs26Watchdog::State state);
    static char const* failReasonName(Fs26Watchdog::FailReason reason);

    Fs26Watchdog const& _watchdog;
    Fs26Device _device;
};

} // namespace fs26
