cmake_minimum_required(VERSION 3.25)
project(obse64_gdk_loader LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

add_library(dsound SHARED src/main.cpp src/dsound.def)
target_compile_definitions(dsound PRIVATE UNICODE _UNICODE)
target_compile_options(dsound PRIVATE /W4 /permissive-)
target_link_libraries(dsound PRIVATE shell32 ole32)
