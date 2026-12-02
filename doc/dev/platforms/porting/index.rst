..
   *******************************************************************************
   Copyright (c) 2026 Accenture

   This program and the accompanying materials are made available under the
   terms of the Apache License Version 2.0 which is available at
   https://www.apache.org/licenses/LICENSE-2.0

   SPDX-License-Identifier: Apache-2.0
   *******************************************************************************

.. _porting_new_platform:

Porting to a New Platform
=========================

Overview
--------

The generic stack in ``libs/bsw`` and the generic part of the ``referenceApp`` do not access
hardware directly. They call a small set of functions and interfaces that a platform must provide.
A port consists of two parts:

- **MCU part** in ``platforms/<mcu>``: drivers (``bsp/``), ``etlImpl``, vendor code, the
  toolchain specifics and optionally a ``hardFaultHandler``. It can be reused by several boards.
- **Board part** in ``executables/referenceApp/platforms/<board>``: ``main``, startup code,
  linker script, ``StaticBsp``, the lifecycle systems, the board configuration
  (``bspConfiguration``) and ``Options.cmake``.

Some interfaces are needed by every board. Others are only used if the corresponding
``PLATFORM_SUPPORT_*`` feature is switched on in the board's ``Options.cmake``. Every option set
to ``ON`` becomes a preprocessor define of the same name.

.. uml::
    :scale: 100%

    hide empty members
    hide circle
    skinparam shadowing false
    skinparam packageStyle rectangle
    skinparam class {
      BackgroundColor<<bsw>> #BBDEFB
      BackgroundColor<<mandatory>> #C8E6C9
      BackgroundColor<<optional>> #FFE0B2
    }

    package "Generic stack (libs/bsw, referenceApp)" {
      class "app_main / lifecycle" as APP <<bsw>>
      class "async (FreeRTOS / ThreadX)" as ASYNC <<bsw>>
      class "timer / logger / console" as UTIL <<bsw>>
      class "cpp2can / docan" as CAN <<bsw>>
      class "cpp2ethernet / lwip / doip" as ETH <<bsw>>
      class "storage" as STO <<bsw>>
      class "DemoSystem / UDS DIDs" as DEMO <<bsw>>
      class "safety" as SAFE <<bsw>>
    }

    package "Platform: mandatory" {
      class "Platform entry" as I_PLAT <<mandatory>>
      class "OS port" as I_OS <<mandatory>>
      class "Interrupt lock" as I_IRQ <<mandatory>>
      class "System timer" as I_TIME <<mandatory>>
      class "UART + stdio" as I_UART <<mandatory>>
      class "Reset" as I_RST <<mandatory>>
    }

    package "Platform: optional (PLATFORM_SUPPORT_*)" {
      class "CAN" as I_CAN <<optional>>
      class "ETHERNET" as I_ETH <<optional>>
      class "STORAGE" as I_STO <<optional>>
      class "IO" as I_IO <<optional>>
      class "WATCHDOG / MPU / ROM_CHECK" as I_SAFE <<optional>>
    }

    APP --> I_PLAT
    APP --> I_RST
    ASYNC --> I_OS
    ASYNC --> I_IRQ
    UTIL --> I_TIME
    UTIL --> I_UART
    CAN ..> I_CAN
    ETH ..> I_ETH
    STO ..> I_STO
    DEMO ..> I_IO
    SAFE ..> I_SAFE

Mandatory Interfaces
--------------------

.. csv-table::
    :header: "Interface", "What to Provide"
    :widths: 20, 80

    "Platform entry", "``main()``, which initializes ``StaticBsp`` and calls ``app_main()``.
    ``platform::platformLifecycleAdd(manager, level)`` to add the board systems (for example
    ``BspSystem``, ``CanSystem``) to the lifecycle manager. ``platform::getStaticBsp()``.
    Startup code, vector table, linker script and clock setup."
    "OS port", "RTOS port configuration (for example ``os/FreeRtosPlatformConfig.h``),
    OS hooks and the ``setupApplicationsIsr()`` callout. Task and ISR group configuration
    comes from ``asyncCoreConfiguration`` and ``asyncBinding``."
    "Interrupt lock", "``interrupts/suspendResumeAllInterrupts.h`` and
    ``interrupts/disableEnableAllInterrupts.h`` (module ``bspInterruptsImpl``)."
    "System timer", "The C functions declared in ``bsp/timer/SystemTimer.h``:
    ``initSystemTimer()``, ``getSystemTicks*()``, ``getSystemTime{Us,Ms,Ns}*()``,
    ``sysDelayUs()`` and ``getFastTicks*()``."
    "UART + stdio", "``bsp/Uart.h`` with a ``bsp::Uart`` that fulfills ``bsp::UartConcept``
    and provides ``Uart::getInstance(Uart::Id::TERMINAL)``. ``putByteToStdout()`` and
    ``getByteFromStdin()`` from ``util/stream/BspStubs.h``, used by the logger and console."
    "Reset", "``softwareSystemReset()`` in ``reset/softwareSystemReset.h`` (module ``bspMcu``)."
    "ETL", "``etlImpl``: the ETL error handler and platform specific ETL profile settings."

Optional Interfaces
-------------------

.. csv-table::
    :header: "Option", "What to Provide"
    :widths: 25, 75

    "``PLATFORM_SUPPORT_CAN``", "``systems::getCanSystem()`` returning a ``can::ICanSystem``.
    One ``can::ICanTransceiver`` per bus, usually derived from ``can::AbstractCANTransceiver``.
    Optionally a ``CanPhy`` for the transceiver chip."
    "``PLATFORM_SUPPORT_ETHERNET``, ``PLATFORM_SUPPORT_IPV6``", "``systems::getEthernetSystem()``
    returning an ``ethernet::IEthernetDriverSystem``. ``ethConfig.h`` and an lwIP ``sys_arch``
    port (``lwipSysArch``)."
    "``PLATFORM_SUPPORT_STORAGE``", "``StaticBsp::getEepromDriver()`` returning an
    ``eeprom::IEepromDriver``."
    "``PLATFORM_SUPPORT_IO``", "``DigitalInput``, ``Output``, ``OutputPwm`` and ``AnalogInput``
    with the board tables in ``bspConfiguration``. See :ref:`learning_hwio`."
    "``PLATFORM_SUPPORT_WATCHDOG``", "``watchdog/Watchdog.h`` with ``bsp::Watchdog``
    (module ``safeBspMcuWatchdog``)."
    "``PLATFORM_SUPPORT_MPU``, ``PLATFORM_SUPPORT_ROM_CHECK``", "MPU setup, the linker symbols
    of the protected regions and the ROM range for the CRC check. MPU also requires
    ``PLATFORM_SUPPORT_IO``."

The options ``TRANSPORT``, ``UDS``, ``OBD_UDS_ADDRESSING``, ``PROGRAMMING_SESSION``,
``UDS_DEMO_SERVICES`` and ``MIDDLEWARE`` only select application features and need no
platform code. UDS still needs CAN or Ethernet as transport.

Steps
-----

#. Create ``platforms/<mcu>`` with ``bsp/``, ``etlImpl`` and the vendor headers. Copy the
   structure of the closest existing platform.
#. Create ``executables/referenceApp/platforms/<board>`` with ``Options.cmake``, ``main``,
   ``bspConfiguration`` and the RTOS core configuration. Start with all optional features set
   to ``OFF``.
#. Add a CMake preset that sets ``BUILD_TARGET_PLATFORM`` to the board name and selects a
   toolchain file.
#. Bring up the mandatory interfaces until the console prints on the terminal UART.
#. Enable the optional features one by one as the drivers become available.

Use the ``posix`` platform as the minimal reference and ``s32k148evb`` as the most complete one.
