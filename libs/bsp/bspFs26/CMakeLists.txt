add_library(bspFs26 src/fs26/Frame.cpp src/fs26/Fs26Device.cpp
                    src/fs26/Fs26Watchdog.cpp src/fs26/Fs26Command.cpp)

target_include_directories(bspFs26 PUBLIC include)

target_link_libraries(bspFs26 PUBLIC util)
