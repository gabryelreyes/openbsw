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
hardware directly. They call a small set of functions and interfaces that the platform provides.
A port is split into two parts:

- **MCU port** in ``platforms/<mcu>``: drivers, RTOS port, ETL implementation, vendor headers
  and the toolchain settings of the chip family. Every board with this MCU reuses it.
  See :ref:`porting_new_mcu`.
- **Board port** in ``executables/referenceApp/platforms/<board>``: ``main``, linker script,
  lifecycle systems, pin and peripheral configuration and the feature selection in
  ``Options.cmake``. It requires an MCU port. See :ref:`porting_new_board`.

.. uml::
    :scale: 100%

    skinparam shadowing false
    skinparam packageStyle rectangle

    package "libs (generic)" #BBDEFB {
      [libs/bsw\ninterfaces + stack] as BSW
      [libs/bsp\ngeneric drivers] as LBSP
      [referenceApp/application] as APP
    }
    package "platforms/<mcu>  (MCU port)" #C8E6C9 {
      [bsp/* drivers] as DRV
      [3rdparty RTOS port] as RTOS
      [etlImpl, hardFaultHandler] as ETL
      [unitTest config] as UT
    }
    package "referenceApp/platforms/<board>  (board port)" #FFE0B2 {
      [main, StaticBsp, systems] as MAIN
      [bspConfiguration] as CFG
      [RTOS core configuration] as OSCFG
      [Options.cmake] as OPT
    }

    DRV ..|> BSW : implements
    DRV ..|> LBSP : implements
    MAIN --> DRV : instantiates
    CFG --> DRV : configures
    OSCFG --> RTOS : configures
    APP --> MAIN : platform callouts
    OPT ..> DRV : selects OPENBSW_PLATFORM

Which Interface Belongs Where
-----------------------------

.. csv-table::
    :header: "Interface", "MCU Port", "Board Port", "Gate"
    :widths: 25, 30, 35, 10

    "Startup, vector table", "chip startup code", "linker script, optional ``boardInit()``", "always"
    "Clock", "``bspClock`` driver", "clock tree values", "always"
    "``SystemTimer.h``", "timer driver", "-", "always"
    "Interrupt lock", "``bspInterruptsImpl``", "-", "always"
    "``bsp::Uart``, stdio", "UART driver", "``UartConfig``, pins", "always"
    "``softwareSystemReset()``", "``bspMcu``", "-", "always"
    "RTOS port", "FreeRTOS / ThreadX core port", "``FreeRtosPlatformConfig.h``, OS hooks", "always"
    "ETL", "``etlImpl``", "``etl_profile``", "always"
    "Platform callouts", "-", "``main``, ``platformLifecycleAdd``, ``getStaticBsp``", "always"
    "``ICanTransceiver``", "CAN controller driver", "``CanSystem``, ``canConfiguration.h``", "CAN"
    "``IEthernetDriverSystem``", "MAC driver, ``lwipSysArch``", "PHY, ``ethConfig.h``", "ETHERNET"
    "``IEepromDriver``", "flash / EEPROM driver", "``StaticBsp::getEepromDriver()``", "STORAGE"
    "``Output``, ``DigitalInput`` ...", "GPIO, ADC, PWM drivers", "IO tables", "IO"
    "``bsp::Watchdog``", "``safeBspMcuWatchdog``", "timeout", "WATCHDOG"
    "MPU, ROM check", "MPU driver", "memory regions in linker script", "MPU, ROM_CHECK"

``Gate`` is the ``PLATFORM_SUPPORT_<Gate>`` option in ``Options.cmake``. Every option set to
``ON`` becomes a preprocessor define of the same name. The options ``TRANSPORT``, ``UDS``,
``OBD_UDS_ADDRESSING``, ``PROGRAMMING_SESSION``, ``UDS_DEMO_SERVICES`` and ``MIDDLEWARE`` need no
platform code.

Recommended Order
-----------------

.. uml::
    :scale: 100%

    skinparam shadowing false
    |MCU port|
    start
    :Build system skeleton
    (preset, platforms/<mcu>, toolchain);
    :Unit-test preset + CI job
    (host build of drivers with mocks);
    :Mandatory drivers
    (timer, interrupts, UART, reset, RTOS port);
    |Board port|
    :Board skeleton, all gates OFF
    (Options.cmake, main, linker script);
    :Board preset + CI build job;
    :Bring-up on hardware
    (console prints);
    repeat
      |MCU port|
      :Optional driver (CAN, IO, ...);
      |Board port|
      :Enable PLATFORM_SUPPORT_<X>;
    repeat while (more features?)
    stop

The MCU port can only be tested on host with mocks. The first board is therefore developed
together with the MCU port. Further boards with the same MCU only need a board port.

.. toctree::
    :maxdepth: 1

    mcu
    board
