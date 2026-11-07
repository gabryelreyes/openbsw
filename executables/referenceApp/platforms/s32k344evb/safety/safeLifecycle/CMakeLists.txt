add_library(safeLifecycle src/safeLifecycle/SafetyManager.cpp)

target_include_directories(safeLifecycle PUBLIC include)

target_link_libraries(safeLifecycle PRIVATE safeSupervisor safeUtils)

if (PLATFORM_SUPPORT_SBC_WATCHDOG)
    target_link_libraries(safeLifecycle PRIVATE safeSbc)
endif ()
