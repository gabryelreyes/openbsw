set(safeLifecycle_SOURCES src/safeLifecycle/SafetyManager.cpp)

# The ISR hooks close the MPU protected regions while a wrapped ISR runs.
if (PLATFORM_SUPPORT_MPU)
    list(APPEND safeLifecycle_SOURCES src/safeLifecycle/IsrHooks.cpp
         src/safeLifecycle/IsrWrapper.cpp)
endif ()

add_library(safeLifecycle ${safeLifecycle_SOURCES})

target_include_directories(safeLifecycle PUBLIC include)

target_link_libraries(safeLifecycle PRIVATE safeSupervisor safeUtils)

if (PLATFORM_SUPPORT_MPU)
    target_link_libraries(safeLifecycle PRIVATE safeMemory bspInterrupts bspMcu)
endif ()

if (PLATFORM_SUPPORT_WATCHDOG)
    target_link_libraries(safeLifecycle PRIVATE safeWatchdog)
endif ()
