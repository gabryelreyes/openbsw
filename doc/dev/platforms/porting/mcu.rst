..
   *******************************************************************************
   Copyright (c) 2026 Accenture

   This program and the accompanying materials are made available under the
   terms of the Apache License Version 2.0 which is available at
   https://www.apache.org/licenses/LICENSE-2.0

   SPDX-License-Identifier: Apache-2.0
   *******************************************************************************

.. _porting_new_mcu:

Porting a New MCU
=================

Overview
--------

An MCU port lives in ``platforms/<mcu>`` and implements the hardware interfaces of
``libs/bsw/bsp`` and ``libs/bsp`` for one chip family. It contains no board specific values.
Pins, clock frequencies, memory layout and enabled features belong to the board
(see :ref:`porting_new_board`). Use ``platforms/stm32`` or ``platforms/s32k1xx`` as template.

Files
-----

.. uml::
    :scale: 100%

    skinparam shadowing false
    skinparam packageStyle folder

    package "platforms/<mcu>" {
      file "CMakeLists.txt" as CM
      package "cmake" {
        file "<chip>.cmake" as CHIP
      }
      package "bsp" {
        file "bspMcu\nregisters, startup, reset" as MCUF
        file "bspClock" as CLK
        file "bspTimer" as TMR
        file "bspInterruptsImpl" as IRQ
        file "bspUart" as UART
        file "bspCan / <x>Transceiver" as CANF
        file "bspIo, bspAdc, bspPwm" as IOF
        file "bspEepromDriver" as EEP
      }
      package "3rdparty" {
        file "vendor headers" as VEND
        file "freertos_<core> / threadx port" as RT
      }
      file "etlImpl" as ETLF
      file "hardFaultHandler" as HF
      file "safety/safeBspMcuWatchdog" as WDGF
      file "unitTest\n(mock config for host build)" as UTF
    }

Interfaces to Implement
-----------------------

.. uml::
    :scale: 100%

    skinparam shadowing false
    hide empty members
    skinparam class {
      BackgroundColor<<libs>> #BBDEFB
      BackgroundColor<<mcu>> #C8E6C9
      BackgroundColor<<optional>> #FFE0B2
    }

    package "libs (generic)" {
      class "SystemTimer.h" as ST <<libs>> {
        initSystemTimer()
        getSystemTicks()
        getSystemTimeUs32Bit()
        sysDelayUs()
      }
      class "suspendResumeAllInterrupts.h" as SR <<libs>> {
        getMachineStateRegisterValueAndSuspendAllInterrupts()
        resumeAllInterrupts()
      }
      class "UartConcept" as UC <<libs>> {
        write(span) : size_t
        read(span) : size_t
      }
      abstract class "can::AbstractCANTransceiver" as ACT <<libs>>
      interface "can::ICanTransceiver" as ICT <<libs>>
      interface "eeprom::IEepromDriver" as IEEP <<libs>>
      class "bsp::Watchdog" as WDG <<libs>>
      class "softwareSystemReset.h" as RST <<libs>>
    }

    package "platforms/<mcu>" {
      class "systemTimer.cpp" as MST <<mcu>>
      class "bspInterruptsImpl" as MSR <<mcu>>
      class "bsp::Uart" as MU <<mcu>>
      class "bspMcu" as MRST <<mcu>>
      class "<Mcu>CanTransceiver" as MCT <<optional>>
      class "EepromDriver" as MEEP <<optional>>
      class "Watchdog.cpp" as MWDG <<optional>>
    }

    ICT <|.. ACT
    ACT <|-- MCT
    IEEP <|.. MEEP
    ST <|.. MST
    SR <|.. MSR
    UC <|.. MU
    RST <|.. MRST
    WDG <|.. MWDG

Green modules are needed by every board. Orange modules are only linked if a board enables
the matching ``PLATFORM_SUPPORT_*`` option.

Build System Changes
--------------------

.. uml::
    :scale: 100%

    skinparam shadowing false
    skinparam packageStyle rectangle

    file "CMakePresets.json\ntests-<mcu>-debug/release\nOPENBSW_PLATFORM=<mcu>" as P #FFE0B2
    file "CMakeLists.txt (root)" as R #FFE0B2
    file "platforms/CMakeLists.txt\nadd_subdirectory(OPENBSW_PLATFORM)" as PL
    file "platforms/<mcu>/CMakeLists.txt" as M #C8E6C9
    file "platforms/<mcu>/cmake/<chip>.cmake" as C #C8E6C9
    file "cmake/toolchains/ArmNoneEabi-common.cmake\n-mcpu, -mfpu, -mfloat-abi" as T #FFE0B2

    P --> R
    R --> PL
    PL --> M
    M --> C
    P ..> T : board presets only

.. csv-table::
    :header: "File", "Change"
    :widths: 35, 65

    "``platforms/<mcu>/CMakeLists.txt``", "New. Includes ``cmake/<chip>.cmake`` and adds the RTOS
    port, ``bsp``, ``etlImpl``, ``safety`` and ``hardFaultHandler``. For
    ``BUILD_EXECUTABLE=unitTest`` it only adds the testable drivers."
    "Root ``CMakeLists.txt``", "Add an ``elseif (OPENBSW_PLATFORM STREQUAL ""<mcu>"")`` branch to
    the unit-test section with ``platforms/<mcu>/unitTest`` and each driver ``test`` folder."
    "``CMakePresets.json``", "Add ``tests-<mcu>-debug`` and ``tests-<mcu>-release``
    with ``BUILD_EXECUTABLE=unitTest`` and ``OPENBSW_PLATFORM=<mcu>``."
    "``cmake/toolchains/ArmNoneEabi-common.cmake``", "Only for a new CPU core. The flags are
    fixed to ``-mcpu=cortex-m4 -mfpu=fpv4-sp-d16``. A different core needs these flags to be
    selectable, for example from ``<chip>.cmake``. A non-Arm core needs a new toolchain file."
    "``bazel/platform/constraints/soc``", "Add ``constraint_value(<mcu>)`` and
    ``config_setting(is_<mcu>)``."
    "``bazel/platform/BUILD.bazel``", "Add a ``<mcu>_unit_test`` platform with
    ``parents = [:posix_unit_test]``."
    "``platforms/<mcu>/**/BUILD.bazel``", "One target per module, restricted with
    ``target_compatible_with`` to the new SoC constraint."
    "``.bazelrc``", "Add ``build:<mcu>_unit_test --platforms=...``."
    "``bazel/toolchain/arm_none_eabi``", "Only for a new CPU core, same reason as CMake."

CI Changes
----------

.. uml::
    :scale: 100%

    skinparam shadowing false

    node "GitHub runner (ubuntu)" {
      node "docker: development image" as DEV {
        artifact ".ci/build.py\ntests-<mcu>-debug\ntests-<mcu>-release" as B
        artifact "bazel test\n--config=<mcu>_unit_test" as BZ
        artifact "clang-tidy (optional)" as CT
      }
    }
    node "GitHub workflows" as WF {
      artifact "build.yml\nmatrix: preset" as BY
      artifact "bazel.yml" as BAZ
      artifact "clang-tidy.yml" as CTY
    }
    BY --> B
    BAZ --> BZ
    CTY --> CT

.. csv-table::
    :header: "File", "Change"
    :widths: 35, 65

    "``.ci/build.py``", "Add ``BuildOpTpl`` entries for both unit-test presets with
    ``platforms=[""linux""]``."
    "``.github/workflows/build.yml``", "Add both presets to ``matrix.preset``, an ``include``
    entry with ``platform: linux`` and the config, and ``exclude`` entries for compiler or C++
    standard combinations that are not supported yet."
    "``.github/workflows/bazel.yml``", "Add a step ``bazel test --config=<mcu>_unit_test //...``."
    "``.github/workflows/clang-tidy.yml``", "Optional. Add ``tests-<mcu>-release`` to the matrix."
    "``docker/development/Dockerfile``", "Only if the MCU needs a toolchain other than
    ``arm-none-eabi`` gcc or clang."
    "``doc/dev/modules/<mcu>.rst``", "New page that globs ``platforms/<mcu>/**/doc/index``.
    Add it to the ``Software Modules`` toctree in ``doc/dev/index.rst``."

The MCU port has no CI job that builds a firmware image. That is done by the board presets
(see :ref:`porting_new_board`).

Build System First or Files First
---------------------------------

.. csv-table::
    :header: "", "Build system first", "Files first"
    :widths: 20, 40, 40

    "Feedback", "Every driver compiles as soon as it is written.", "First compile after many
    files exist. Errors pile up."
    "Unit tests", "Run from the first driver on, also in CI.", "Added late, often skipped."
    "Rework", "Low. Small, buildable commits.", "High. Paths, targets and includes are fixed
    at the end."
    "Effort up front", "Preset, empty ``platforms/<mcu>`` and one stub driver.", "None."
    "Review", "One small PR per step.", "One large PR."

**Recommendation: build system first.** Create the presets, ``platforms/<mcu>/CMakeLists.txt``
and the unit-test branch with a single stub driver, and add the CI job. Then add the drivers
one by one. Each step stays buildable and tested. Copying files first only pays off when the
port is an almost identical sibling of an existing MCU family.
