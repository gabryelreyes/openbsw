add_executable(bspFs26Test src/FrameTest.cpp src/Fs26DeviceTest.cpp
                           src/Fs26WatchdogTest.cpp src/Fs26CommandTest.cpp)

target_include_directories(bspFs26Test PRIVATE include)

target_link_libraries(bspFs26Test PRIVATE bspFs26 gtest_main)

gtest_discover_tests(bspFs26Test PROPERTIES LABELS "bspFs26Test")
