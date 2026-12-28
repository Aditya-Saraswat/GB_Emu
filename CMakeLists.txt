cmake_minimum_required(VERSION 3.20)
project(gb_emu VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_package(SDL2 REQUIRED)

add_executable(gb_emu
        src/main.cpp
        src/GameBoy.cpp
        src/Bus.cpp
        src/Cartridge.cpp
        src/CPU.cpp
        src/PPU.cpp
        src/Timer.cpp
        src/CPU_Instructions.cpp
)

target_include_directories(gb_emu PRIVATE include)

if(TARGET SDL2::SDL2)
    target_link_libraries(gb_emu PRIVATE SDL2::SDL2)
else()
    target_include_directories(gb_emu PRIVATE ${SDL2_INCLUDE_DIRS})
    target_link_libraries(gb_emu PRIVATE ${SDL2_LIBRARIES})
endif()

target_compile_options(gb_emu PRIVATE
    -Wall
    -Wextra
    -Wpedantic
    -Wconversion
    -Wsign-conversion
)