add_library(bspEmiosPwm src/emiosPwm/EmiosPwm.cpp)

target_include_directories(bspEmiosPwm PUBLIC include)

target_link_libraries(bspEmiosPwm PUBLIC bsp bspMcu)
