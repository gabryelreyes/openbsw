add_library(bspLpspi src/bsp/Lpspi.cpp)

target_include_directories(bspLpspi PUBLIC include)

target_link_libraries(bspLpspi PUBLIC bspMcu)
