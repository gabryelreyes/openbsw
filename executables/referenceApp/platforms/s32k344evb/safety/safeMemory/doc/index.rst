..
   *******************************************************************************
   Copyright (c) 2026 Accenture

   This program and the accompanying materials are made available under the
   terms of the Apache License Version 2.0 which is available at
   https://www.apache.org/licenses/LICENSE-2.0

   SPDX-License-Identifier: Apache-2.0
   *******************************************************************************

.. _s32k344_safeMemory:

safeMemory (S32K344)
====================

The safeMemory module of the S32K344EVB protects the safety relevant RAM with the memory
protection unit of the Cortex-M7 core. It offers the same API as the :ref:`safeMemory` module of
the S32K148EVB, so the safety lifecycle, the ISR hooks and the ``safety`` console command are
shared with that board (the safe IO parts of the console command have no effect here, as the safe
IO monitoring is not ported).

Key Features
------------

1. Memory Protection Unit (MPU) protection of the safety RAM and the safety task stack

The ECC error handling and the ROM check of the S32K148 are not ported yet.

.. tolerant-toctree::
    :hidden:

    user/mpu
