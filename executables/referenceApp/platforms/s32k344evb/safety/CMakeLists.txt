add_subdirectory(safeIo)
add_subdirectory(safeLifecycle)

if (PLATFORM_SUPPORT_SBC_WATCHDOG)
    add_subdirectory(safeSbc)
endif ()
