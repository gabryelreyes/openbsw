..
   *******************************************************************************
   Copyright (c) 2026 Accenture

   This program and the accompanying materials are made available under the
   terms of the Apache License Version 2.0 which is available at
   https://www.apache.org/licenses/LICENSE-2.0

   SPDX-License-Identifier: Apache-2.0
   *******************************************************************************

bspEmiosPwm (S32K3xx)
=====================

Overview
--------

The module ``bspEmiosPwm`` implements the PWM output driver ``bios::EmiosPwm``
for one instance of the S32K3xx eMIOS (enhanced modular IO subsystem). The
board configuration owns the driver instance, routes the pads to the eMIOS
channels and connects the channels to the generic ``bios::OutputPwm`` as a
dynamic PWM client.

The driver only accesses the eMIOS register block it is given, so it is
tested on the host against a register block in memory
(``tests-s32k3xx-debug`` preset, ``bspEmiosPwmTest``).

Operation
---------

One type X channel of the instance, the time base, runs in MCB mode (modulus
counter buffered, up counting on the internal clock) and drives the global
counter bus A. The output channels run in OPWMB mode (output PWM buffered) on
counter bus A, so all outputs of an instance share one period:

- The global prescaler (MCR[GPRE]) divides the module clock down to the
  counter clock. The configuration gives the module clock and the divide
  ratio; the counter clock has to be a whole number of MHz, as periods and
  duty cycles are converted to counter ticks with a tick time of a whole
  fraction of a microsecond.
- The counter is 16 bit wide. With 10 ticks per microsecond (160 MHz module
  clock, prescaler 16) the period ranges from 1 us to 6553 us.
- The time base register A holds the period in ticks, the counter runs from 1
  to A. Each output channel holds the period in register B and the duty cycle
  (high time) in register A. The B match drives the output high, the A match
  drives it low. A = 0 keeps the output low (0 %), A = B keeps it high (100 %).
- Writes to A and B while a channel runs in OPWMB or MCB mode go to the shadow
  registers and take effect at the next period boundary, so duty and period
  updates are glitch free. The driver does not use the output update disable
  (OUDIS), so a period change that straddles a period boundary can run one
  period with the old period and the new duty.
- Mode changes go through GPIO mode, in which writes to A and B load both the
  active and the shadow registers.

``init()`` sets the global prescaler (not enabled yet) and configures the time
base channel. ``initChannel()`` puts an output channel into GPIO output mode
driving low with the period loaded and 0 % duty. ``start()`` enables the global
prescaler and the time base, ``startChannel()`` switches a channel to OPWMB
mode with 0 % duty. ``stopChannel()`` puts a channel back into GPIO output mode
driving low. ``setDuty()`` takes the duty cycle in 0.01 % steps, ``setPeriod()``
the period in microseconds for the whole instance and rescales the duty cycle
of every prepared channel.

The outputs idle low in every state (GPIO mode, at the start of OPWMB mode, at
0 % duty), so the board configuration can route the pad to the eMIOS once the
channel runs without a glitch. The driver does not freeze the counters in
debug mode (MCR[FRZ] = 0): the outputs keep running while the core is halted.

The eMIOS module clock has to be enabled in the MC_ME before ``init()``
(see ``bspClock``).
