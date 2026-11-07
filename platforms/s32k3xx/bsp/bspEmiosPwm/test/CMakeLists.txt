# The driver only accesses the eMIOS register block it is given, so it is
# tested against a register block in memory. The test include directory comes
# first: its mcu/mcu.h only pulls in the eMIOS register layout from bspMcu.
add_executable(bspEmiosPwmTest src/EmiosPwmTest.cpp
                               ../src/emiosPwm/EmiosPwm.cpp)

target_include_directories(bspEmiosPwmTest PRIVATE include ../include
                                                   ../../bspMcu/include)

target_link_libraries(bspEmiosPwmTest PRIVATE bsp gtest_main)

gtest_discover_tests(bspEmiosPwmTest PROPERTIES LABELS "bspEmiosPwmTest")
