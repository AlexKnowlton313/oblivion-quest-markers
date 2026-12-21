cmake_minimum_required(VERSION 3.25)
project(obse64_gdk_loader LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
add_compile_definitions(UNICODE _UNICODE)
add_compile_options(/W4 /permissive- /utf-8)

# The loader, installed next to the game as dsound.dll
add_library(dsound SHARED src/main.cpp src/addresses.cpp src/dsound.def)
target_link_libraries(dsound PRIVATE shell32 ole32 version)

# Checks addresses.txt against a dump of the game, without starting it
add_executable(addrcheck src/addrcheck.cpp src/addresses.cpp)
