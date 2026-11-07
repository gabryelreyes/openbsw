..
   *******************************************************************************
   Copyright (c) 2026 Accenture

   This program and the accompanying materials are made available under the
   terms of the Apache License Version 2.0 which is available at
   https://www.apache.org/licenses/LICENSE-2.0

   SPDX-License-Identifier: Apache-2.0
   *******************************************************************************

Memory Protection
=================

The S32K344 has no system MPU like the S32K148; the protection is built on the ARMv7-M MPU of the
Cortex-M7 core (16 regions). Two regions are configured, everything else is covered by the default
memory map through the privileged background region (``PRIVDEFENA``), so flash, the rest of the
SRAM, the DTCM and the peripherals keep the attributes they have with the MPU switched off.

.. csv-table:: MPU regions
   :header: "Region", "Content", "Size", "Normal access", "Gated access"
   :widths: 10, 30, 15, 20, 25

   "0 (``FUSA_REGION``)", "``.mpu_bss``, the uninitialized data of the safety libraries", "2 KB", "read only", "full access inside ``SafetyShell``, ``ProtectedRamScopedUnlock`` and the safety cyclic"
   "1 (``SAFETY_STACK_REGION``)", "``.safety_stack``, the stack of the safety task", "2 KB", "full access", "read only while a wrapped ISR runs"

A region of the core MPU must be a power of two in size and aligned to its size. The linker script
therefore places ``.mpu_bss`` and ``.safety_stack`` in 2 KB aligned sections of the system SRAM
(``MPU_BSS_REGION_SIZE``, ``SAFETY_STACK_REGION_SIZE``) and asserts that the protected RAM fits and
that the safety stack fills its region exactly. Both regions use the memory attributes of the
system SRAM in the default memory map (normal memory, write back, write allocate, not shareable),
so switching the access permission needs no cache maintenance.

All tasks and ISRs run privileged on this platform, so "read only" is the access permission that
is read only for privileged and unprivileged code alike. A write to a closed region raises a
precise MemManage exception with the faulting address in ``MMFAR``; the handler in
``main/src/os/isr/isr_sys.cpp`` logs the fault status registers and resets the system.

The core MPU has no lock. The cyclic check of ``safe_memory::cyclic()`` therefore reads back the
control register and every region: a disabled MPU triggers the ``mpuEnableMonitor``, a region that
deviates from the configuration (or a stray enabled region, or a disabled MemManage exception)
triggers the ``mpuConfigMonitor`` with the region number as context.

The linker links all safety relevant symbols into the section ``.mpu_bss`` by the archive name
(``libsafe*``). Preinitialized variables would be linked into ``.mpu_data``, which has no load
address; the linker aborts if it is not empty, so safety relevant modules must not contain
preinitialized variables. The ``.safety_stack`` section is not zeroed by the startup code (the
ECC initialization writes it, FreeRTOS fills the stack when the task is created).

Public API
----------

The public API of `MemoryProtection` consists of following methods:

.. sourceinclude:: include/safeMemory/MemoryProtection.h
    :start-after: PUBLIC_API_START
    :end-before: PUBLIC_API_END
    :language: c++
    :dedent: 0
