cmake_minimum_required(VERSION 3.25)
# One version for both DLLs: the one in xmake.lua
file(STRINGS ../xmake.lua version_line REGEX "^set_version")
string(REGEX MATCH "[0-9]+\\.[0-9]+\\.[0-9]+" version "${version_line}")
project(obse64_gdk_loader VERSION ${version} LANGUAGES CXX RC)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
add_compile_definitions(UNICODE _UNICODE)
add_compile_options(/W4 /permissive- /utf-8)

# The loader, installed next to the game as dsound.dll
configure_file(src/version.rc.in version.rc @ONLY)
add_library(dsound SHARED src/main.cpp src/addresses.cpp src/dsound.def ${CMAKE_CURRENT_BINARY_DIR}/version.rc)
target_compile_definitions(dsound PRIVATE LOADER_VERSION="${PROJECT_VERSION}")
target_link_libraries(dsound PRIVATE shell32 ole32 version)

# Checks addresses.txt against a dump of the game, without starting it
add_executable(addrcheck src/addrcheck.cpp src/addresses.cpp)
