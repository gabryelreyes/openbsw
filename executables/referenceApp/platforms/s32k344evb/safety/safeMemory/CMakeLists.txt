add_library(
    safeMemory
    src/safeMemory/MemoryLocations.cpp src/safeMemory/MemoryProtection.cpp
    src/safeMemory/SafeMemory.cpp)

target_include_directories(safeMemory PUBLIC include)

target_link_libraries(safeMemory PUBLIC bspMcu bspInterrupts safeSupervisor)
