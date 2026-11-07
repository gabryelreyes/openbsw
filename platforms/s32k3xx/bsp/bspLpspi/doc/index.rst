..
   *******************************************************************************
   Copyright (c) 2026 Accenture

   This program and the accompanying materials are made available under the
   terms of the Apache License Version 2.0 which is available at
   https://www.apache.org/licenses/LICENSE-2.0

   SPDX-License-Identifier: Apache-2.0
   *******************************************************************************

bspLpspi (S32K3xx)
==================

Overview
--------

The module ``bspLpspi`` implements a minimal polling SPI controller driver on
the S32K3xx LPSPI peripheral. It is written for register-style SPI devices
such as the FS26 system basis chip: every call to ``bsp::Lpspi::transfer()``
exchanges one frame of up to 32 bits with the peripheral chip select asserted
for exactly the frame length. There is no interrupt or DMA support and no
FIFO batching.

Usage
-----

- The board configures the pin multiplexing and the peripheral clock gate of
  the instance and fills a ``bsp::Lpspi::Config`` with the instance, its
  functional clock, the requested SCK frequency, the chip select, the clock
  mode, the frame size and the minimum chip select timing.
- ``init()`` resets the instance, derives the SCK divider (the next lower
  reachable frequency) and the chip select delays and enables the controller.
  It returns ``false`` if the configuration is out of range.
- ``transfer()`` blocks until the frame is complete with a bounded poll and
  returns ``false`` on a timeout, after which the FIFOs are flushed.
- The clock keeps running while the core is halted by a debugger so a frame
  in flight completes instead of leaving the chip select asserted.

The driver is used by one context at a time; callers that share an instance
between tasks must serialize the calls to ``transfer()``.
