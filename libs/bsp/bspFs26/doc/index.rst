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

.. toctree::
   :maxdepth: 1

   user/index
