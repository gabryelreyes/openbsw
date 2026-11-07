add_executable(MemoryProtectionTest src/MemoryProtectionTest.cpp)

target_include_directories(MemoryProtectionTest PRIVATE include ../include
                                                        ../src)

target_link_libraries(MemoryProtectionTest PRIVATE gmock gtest_main)

gtest_discover_tests(MemoryProtectionTest PROPERTIES LABELS
                                                     "MemoryProtectionTest")
