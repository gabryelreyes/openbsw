add_library(
    bspConfiguration
    src/bsp/adc/AnalogInput.cpp src/bsp/stdIo/stdIo.cpp
    src/bsp/SystemTimer/SystemTimer.cpp src/bsp/uart/UartConfig.cpp)

target_include_directories(bspConfiguration PUBLIC include)

if (PLATFORM_SUPPORT_PWM)
    target_sources(bspConfiguration PRIVATE src/bsp/io/outputPwm/PwmSupport.cpp)
    target_link_libraries(bspConfiguration PUBLIC bspEmiosPwm)
endif ()

target_link_libraries(
    bspConfiguration
    PUBLIC bsp
           bspAdc
           bspInterrupts
           bspIo
           bspMcu
           bspOutputPwm
           bspUart)
