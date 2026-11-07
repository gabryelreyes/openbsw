add_library(
    bspConfiguration
    src/bsp/adc/AnalogInput.cpp src/bsp/stdIo/stdIo.cpp
    src/bsp/SystemTimer/SystemTimer.cpp src/bsp/uart/UartConfig.cpp)

target_include_directories(bspConfiguration PUBLIC include)

target_link_libraries(
    bspConfiguration
    PUBLIC bsp
           bspAdc
           bspInterrupts
           bspIo
           bspMcu
           bspOutputPwm
           bspUart)

if (PLATFORM_SUPPORT_SBC_WATCHDOG)
    target_sources(bspConfiguration PRIVATE src/bsp/sbc/SbcConfig.cpp)
    target_link_libraries(bspConfiguration PUBLIC bspFs26 bspLpspi)
endif ()
