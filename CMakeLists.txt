cmake_minimum_required(VERSION 3.13)
include($ENV{PICO_SDK_PATH}/external/pico_sdk_import.cmake)

project(mlx90640_pico C CXX)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)

pico_sdk_init()

add_executable(mlx90640_pico
  main.cpp
  MLX90640_API.c
  mlx_i2c_pico.cpp
)

target_include_directories(mlx90640_pico PRIVATE ${CMAKE_CURRENT_LIST_DIR})

target_link_libraries(mlx90640_pico
  pico_stdlib
  hardware_i2c
)

pico_enable_stdio_usb(mlx90640_pico 1)
pico_enable_stdio_uart(mlx90640_pico 0)

pico_add_extra_outputs(mlx90640_pico)
