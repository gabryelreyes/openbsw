/********************************************************************************
 * Copyright (c) 2026 Accenture
 *
 * This program and the accompanying materials are made available under the
 * terms of the Apache License Version 2.0 which is available at
 * https://www.apache.org/licenses/LICENSE-2.0
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/

#include "systems/BspSystem.h"

namespace systems
{

BspSystem::BspSystem(::async::ContextType const context, StaticBsp& staticBsp)
: ::lifecycle::SingleContextLifecycleComponent(context)
, _context(context)
, _timeout()
, _staticBsp(staticBsp)
, _analogTester()
, _digitalInputTester()
, _outputTester()
, _asyncAnalogTester(_analogTester, context)
, _asyncDigitalInputTester(_digitalInputTester, context)
, _asyncOutputTester(_outputTester, context)
#ifdef PLATFORM_SUPPORT_SBC_WATCHDOG
, _fs26Command(staticBsp.getSbcWatchdog(), staticBsp.getSbcSpi())
, _asyncFs26Command(_fs26Command, context)
#endif
{}

void BspSystem::init() { transitionDone(); }

void BspSystem::run()
{
    ::async::scheduleAtFixedRate(_context, *this, _timeout, 10U, ::async::TimeUnit::MILLISECONDS);
    transitionDone();
}

void BspSystem::shutdown()
{
    _timeout.cancel();
#ifdef PLATFORM_SUPPORT_SBC_WATCHDOG
    // The shared safety system does not call into the board on shutdown, so
    // the FS26 is returned to INIT_FS from here. Refreshes stop afterwards.
    // This runs in the BSP task while the safety task keeps calling
    // refresh(): that is safe because the safety task has the higher
    // priority and never blocks inside a refresh, so it either completes a
    // refresh before this call proceeds or sees the prepared flag.
    (void)_staticBsp.getSbcWatchdog().prepareReset();
#endif
    transitionDone();
}

void BspSystem::execute() { _staticBsp.cyclic(); }

} // namespace systems
