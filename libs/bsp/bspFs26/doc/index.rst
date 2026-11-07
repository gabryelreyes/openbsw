..
   *******************************************************************************
   Copyright (c) 2026 Accenture

   This program and the accompanying materials are made available under the
   terms of the Apache License Version 2.0 which is available at
   https://www.apache.org/licenses/LICENSE-2.0

   SPDX-License-Identifier: Apache-2.0
   *******************************************************************************

bspFs26 - FS26 safety system basis chip
=======================================

Overview
--------

The module ``bspFs26`` talks to an NXP FS26 safety system basis chip over SPI.
It is hardware independent: the only link to the board is the ``fs26::ISpi``
interface, which exchanges one 32-bit frame per call. The board adapts its SPI
controller driver to it, the unit tests replace it with a behavioural model of
the FS26.

- ``fs26/Fs26Registers.h`` lists the register addresses and bit definitions
  used by the driver (main register space 0x00..0x19, fail-safe register space
  0x40..0x59).
- ``fs26/Frame.h`` builds request frames and parses responses. A frame is
  32 bits, MSB first: the 7-bit register address, a read/write bit, 16 data
  bits and a CRC-8 (polynomial 0x1D, initial value 0xFF, no reflection, no
  final XOR) over the three upper bytes. A response carries eight device
  status flags in its upper byte. The file also implements the challenger
  watchdog answer and the key of the FS0B release command.
- ``fs26::Fs26Device`` reads and writes registers, verifies writes by reading
  them back, writes the INIT_FS registers together with their NOT twins and
  keeps link statistics (frames, transfer failures, CRC errors, read-back
  mismatches, frames with the FS_G and COM_G status flags).
- ``fs26::Fs26Watchdog`` implements the challenger watchdog on top of
  ``Fs26Device``. All timing is external: the board calls ``refresh()`` from
  its safety cycle at the rate the configured window requires.
- ``fs26::Fs26Command`` provides the console command group ``fs26`` (see the
  user documentation).

Watchdog state machine
----------------------

``init()`` identifies the device (FS26 family, an ASIL D variant with the
challenger watchdog; anything else ends in ``FAILED`` without a refresh), then
acts on ``FS_STATES``:

- ``INIT_FS`` (power-up, or after ``prepareReset()``): the six INIT_FS
  registers (OV/UV reactions, safe inputs, fail-safe state machine, watchdog
  configuration, window duration) are written together with their NOT twins
  and read back; the first refresh closes INIT_FS.
- any other state (MCU-only reset, the FS26 kept its locked configuration):
  the registers are read back and compared with the expected values; a
  mismatch or ``REG_CORRUPT`` leads to ``DEGRADED``, which keeps refreshing.
- ``DBG_MODE`` set: the FS26 ignores the window and FS0B cannot be released;
  the same code runs and the state is reported as ``DEBUG``.

``refresh()`` reads ``FS_WD_TOKEN``, computes the answer (token * 4 + 2,
inverted in 32 bits, divided by 4, truncated to 16 bits) and writes
``FS_WD_ANSWER``. A failed token read is retried once; a lost answer response
is not, because the device may have accepted the frame and a second answer
would fall into the closed window. After ``maxConsecutiveFailures`` failed
refreshes the state becomes ``FAILED`` and no further frames are sent. Every
``checkInterval`` refreshes the watchdog error and refresh counters, the fault
error counter and ``FS_DIAG_SAFETY1`` are read; ``BAD_WD_DATA`` or
``BAD_WD_TIMING`` without a failure on the MCU side means the device rejects
answers the MCU considers good and leads to ``DEGRADED``. With
``releaseFs0b`` set, FS0B is released once the fault error counter is 0 and
``goodRefreshesBeforeRelease`` refreshes were accepted (not in debug mode).

``prepareReset()`` is called before an orderly reset: one refresh, then
``GOTO_INIT`` in ``FS_SAFE_IOS_1`` and a bounded poll until ``FS_STATES``
reports ``INIT_FS``, so the next boot configures the device again. Refreshes
are no-ops afterwards. Resets that bypass the orderly shutdown leave the
device running; the next ``init()`` then takes the verification branch.

.. toctree::
   :maxdepth: 1

   user/index
