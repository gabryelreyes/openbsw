add_executable(S32k3WatchdogTest src/WatchdogTest.cpp)

target_include_directories(S32k3WatchdogTest PRIVATE include ../include ../src)

target_link_libraries(S32k3WatchdogTest PRIVATE etl gmock gtest_main)

gtest_discover_tests(S32k3WatchdogTest PROPERTIES LABELS "S32k3WatchdogTest")
