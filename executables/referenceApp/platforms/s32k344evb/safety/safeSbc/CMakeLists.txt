add_library(safeSbc src/safeSbc/SafeSbc.cpp)

target_include_directories(safeSbc PUBLIC include)

target_link_libraries(
    safeSbc
    PUBLIC bspFs26
    PRIVATE bspMcu)
