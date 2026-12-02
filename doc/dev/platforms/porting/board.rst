..
   *******************************************************************************
   Copyright (c) 2026 Accenture

   This program and the accompanying materials are made available under the
   terms of the Apache License Version 2.0 which is available at
   https://www.apache.org/licenses/LICENSE-2.0

   SPDX-License-Identifier: Apache-2.0
   *******************************************************************************

.. _porting_new_board:

Porting a New Board
===================

Overview
--------

A board port lives in ``executables/referenceApp/platforms/<board>``. It connects the generic
``referenceApp`` to the drivers of an existing MCU port (see :ref:`porting_new_mcu`). It holds
everything that differs between two boards with the same chip: pins, clocks, memory layout,
transceivers and the enabled features. Use ``nucleo_g474re`` as a minimal template and
``s32k148evb`` as the most complete one.

**Prerequisite:** the MCU port exists and its unit-test preset builds.

Files
-----

.. uml::
    :scale: 100%

    skinparam shadowing false
    skinparam packageStyle folder

    package "executables/referenceApp/platforms/<board>" {
      file "Options.cmake\nOPENBSW_PLATFORM, chip,\nPLATFORM_SUPPORT_*" as OPT
      file "CMakeLists.txt\nsubdirs + RTOS port aliases" as CM
      package "main" {
        file "src/main.cpp" as MAIN
        file "src/lifecycle/StaticBsp.cpp" as SB
        file "src/systems/*System.cpp" as SYS
        file "src/osHooks, src/os/isr" as ISR
        file "linkerscript" as LD
      }
      package "bspConfiguration" {
        file "uart/UartConfig.h" as UCFG
        file "can/canConfiguration.h" as CCFG
        file "io, adc, pwm tables" as IOCFG
      }
      file "freeRtosCoreConfiguration\nthreadXCoreConfiguration" as OSCFG
      file "ethConfiguration (ETHERNET)" as ETHCFG
      file "safety (WATCHDOG, MPU)" as SAF
    }

Classes to Implement
--------------------

.. uml::
    :scale: 100%

    skinparam shadowing false
    hide empty members
    skinparam class {
      BackgroundColor<<libs>> #BBDEFB
      BackgroundColor<<mcu>> #C8E6C9
      BackgroundColor<<board>> #FFE0B2
    }

    interface "lifecycle::ILifecycleComponent" as ILC <<libs>>
    interface "systems::ICanSystem" as ICS <<libs>> {
      getCanTransceiver(busId)
    }
    interface "eeprom::IEepromDriver" as IEEP <<libs>>

    class "StaticBsp" as SB <<board>> {
      init()
      getEepromDriver()
    }
    class "BspSystem" as BS <<board>>
    class "CanSystem" as CS <<board>>
    class "main.cpp" as MAIN <<board>> {
      main()
      boardInit() optional
      setupApplicationsIsr()
      platformLifecycleAdd(mgr, level)
      getStaticBsp()
      getCanSystem()
    }

    class "<Mcu>CanTransceiver" as CT <<mcu>>
    class "EepromDriver" as ED <<mcu>>
    class "Uart, Clock, Timer, Io" as DRV <<mcu>>

    ILC <|.. BS
    ILC <|.. CS
    ICS <|.. CS
    CS *-- CT
    SB *-- ED
    SB *-- DRV
    ED ..|> IEEP
    MAIN --> SB
    MAIN --> BS
    MAIN --> CS
    BS --> SB : cyclic()

Startup Sequence
----------------

.. uml::
    :scale: 100%

    skinparam shadowing false
    participant "startup code\n(MCU)" as SU
    participant "main.cpp\n(board)" as M
    participant "StaticBsp\n(board)" as SB
    participant "app_main\n(generic)" as APP
    participant "LifecycleManager" as LM
    participant "RTOS" as OS

    SU -> M : boardInit() (optional)
    note right: clocks, watchdog off,\nno C++ globals yet
    SU -> SU : init .data / .bss, constructors
    SU -> M : main()
    M -> SB : init()
    M -> APP : app_main()
    APP -> M : platformLifecycleAdd(level 1..9)
    M -> LM : addComponent(BspSystem, CanSystem, ...)
    APP -> OS : start scheduler
    OS -> M : setupApplicationsIsr()
    note right: enable CAN, UART ... IRQs
    LM -> LM : init / run components

Build System Changes
--------------------

.. csv-table::
    :header: "File", "Change"
    :widths: 35, 65

    "``<board>/Options.cmake``", "Set ``OPENBSW_PLATFORM`` to the MCU folder, the chip variable
    and all ``PLATFORM_SUPPORT_*`` options. Start with all optional features ``OFF``."
    "``<board>/CMakeLists.txt``", "Add ``bspConfiguration``, ``main``, ``safety`` and the RTOS
    core configuration. Create the aliases ``freeRtosPort``, ``freeRtosPortImpl`` or
    ``threadXPort``, ``threadXPortImpl`` to the RTOS port of the MCU."
    "``<board>/main/CMakeLists.txt``", "Library ``main`` linked with the MCU drivers and
    ``startUp`` with the linker script in ``PROP_LINKER_SCRIPT``."
    "``CMakePresets.json``", "Add ``<board>-freertos`` and ``<board>-threadx`` with
    ``BUILD_EXECUTABLE=referenceApp``, ``BUILD_TARGET_PLATFORM=<BOARD>``,
    ``BUILD_TARGET_RTOS`` and the toolchain file. ``BUILD_TARGET_PLATFORM`` in lower case must
    match the board folder name."
    "Root ``CMakeLists.txt``", "Only for Ethernet. Map ``BUILD_TARGET_PLATFORM`` to
    ``OPENBSW_PLATFORM_DIR=platforms/<mcu>``, which provides ``lwipSysArch``."
    "``bazel/platform/BUILD.bazel``", "Add ``platform(<board>)`` with the SoC constraint, the
    feature flags and the label flags for MCU drivers, RTOS port and board configuration."
    "``.bazelrc``", "Add ``build:<board> --platforms=//bazel/platform:<board>``."
    "``<board>/**/BUILD.bazel``", "One target per board module."

CI and Test Setup
-----------------

.. uml::
    :scale: 100%

    skinparam shadowing false

    node "GitHub runner (ubuntu)" {
      node "docker: development image" {
        artifact ".ci/build.py\n<board>-freertos\n<board>-threadx" as B
        artifact "bazel build --config=<board>" as BZ
        artifact "app.referenceApp.elf" as ELF
      }
    }
    node "HIL runner (optional, self-hosted)" as HIL {
      node "<board>" as BRD
      node "debug probe" as DBG
      node "USB-CAN / UART" as IF
    }
    B --> ELF
    ELF ..> DBG : flash
    DBG --> BRD : SWD / JTAG
    IF --> BRD : CAN, UART
    HIL ..> IF : pytest

.. csv-table::
    :header: "File", "Change"
    :widths: 35, 65

    "``.ci/build.py``", "Add ``BuildOpTpl`` entries for both board presets with
    ``platforms=[""arm""]`` and ``build_dir=""build/<preset>""``."
    "``.github/workflows/build.yml``", "Add both presets to ``matrix.preset`` and an ``include``
    entry with ``platform: arm`` and ``config: RelWithDebInfo``. The ELF artifact upload runs
    automatically for ``arm`` presets."
    "``.github/workflows/bazel.yml``", "Add a step ``bazel build --config=<board> //...``."
    "``.ci/<board>_pytest.py``", "Optional. Hardware-in-the-loop tests like
    ``s32k148_pytest.py``. Needs a runner with the board attached."
    "``doc/dev/platforms/<board>/index.rst``", "New page with features, pinout and build
    instructions. Add it to the ``Platforms`` toctree in ``doc/dev/index.rst``."

Steps
-----

Always set up the build system first, then adapt the files one at a time.

#. **Skeleton.** Copy the board folder of the closest board with the same MCU and rename it.
   Set all optional ``PLATFORM_SUPPORT_*`` options to ``OFF`` in ``Options.cmake``.
#. **Presets.** Add ``<board>-freertos`` and ``<board>-threadx`` to ``CMakePresets.json``,
   including ``buildPresets``. Build until it links.

   .. code-block:: bash

       cmake --preset <board>-freertos
       cmake --build --preset <board>-freertos

#. **CI.** Add the presets to ``.ci/build.py`` and ``build.yml``. Add the Bazel platform,
   the ``.bazelrc`` config and the ``bazel.yml`` step.
#. **Bring-up.** Adapt the clock values, linker script, ``UartConfig`` and ``main.cpp`` until
   the console prints on the terminal UART.
#. **Features.** Enable one ``PLATFORM_SUPPORT_*`` option at a time. Add the matching system
   (for example ``CanSystem``) and configuration, and update the Bazel platform flags.
#. **Documentation.** Add ``doc/dev/platforms/<board>/index.rst``.
