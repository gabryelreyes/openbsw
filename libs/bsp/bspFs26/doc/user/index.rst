..
   *******************************************************************************
   Copyright (c) 2026 Accenture

   This program and the accompanying materials are made available under the
   terms of the Apache License Version 2.0 which is available at
   https://www.apache.org/licenses/LICENSE-2.0

   SPDX-License-Identifier: Apache-2.0
   *******************************************************************************

User Documentation
==================

ISpi
----
 - The SPI link to the FS26: one 32-bit frame per call with the chip select
   asserted for exactly 32 clocks, ``false`` when the transfer did not complete.
   Implemented by the board on top of its SPI controller driver.

Frame
-----
 - ``buildRead()`` / ``buildWrite()`` create request frames, ``parseResponse()``
   checks the CRC of a response and extracts the status byte and the data.
 - ``challengerAnswer()`` computes the answer to a watchdog token,
   ``releaseKey()`` the key of the FS0B/FS1B release command.

Fs26Device
----------
 - Register access over an ``ISpi`` with CRC checking and statistics.
 - ``writeVerified()`` reads a register back after the write, with a mask for
   read-only bits; ``writeInitPair()`` writes an INIT_FS register and its NOT
   twin, which must be the next SPI access, and verifies both.

Fs26Watchdog
------------
 - The challenger watchdog state machine: ``init()`` at boot, ``refresh()``
   from the safety cycle, ``prepareReset()`` before an orderly reset.
 - ``getState()`` reports ``NORMAL``, ``DEBUG``, ``DEGRADED`` or ``FAILED``;
   ``getDiagnostics()`` the counters and flags for the console command.

Fs26Command
-----------
 - The console command group ``fs26``:

.. csv-table::
   :header: "Command", "Description"
   :widths: 25, 60

   "fs26 id", "Print the device id (family, device id, watchdog type)"
   "fs26 state", "Print the watchdog state, the mode flags and the last FS_STATES value"
   "fs26 stats", "Print the refresh, counter and link statistics"
   "fs26 rd <addr>", "Read a register, e.g. ``fs26 rd 0x57`` for FS_STATES"
   "fs26 wr <addr> <value>", "Write a register; INIT_FS registers and the answer register are rejected"
