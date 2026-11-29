cmake_minimum_required(VERSION 3.18)
project(AltverZMod CXX)

# DOBBY_DIR: Dobby source tree (jmpews/Dobby @ 0932d69). build.sh fetches it.
set(DOBBY_DIR "" CACHE PATH "Path to Dobby source")
if(NOT DOBBY_DIR)
  message(FATAL_ERROR "Set -DDOBBY_DIR=<Dobby source dir>")
endif()

set(DOBBY_DEBUG OFF CACHE BOOL "" FORCE)
set(Plugin.SymbolResolver OFF CACHE BOOL "" FORCE)
set(Plugin.Android.BionicLinkerUtil OFF CACHE BOOL "" FORCE)
add_subdirectory(${DOBBY_DIR} dobby EXCLUDE_FROM_ALL)

add_library(AltverZMod SHARED main.cpp)
target_include_directories(AltverZMod PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_options(AltverZMod PRIVATE -O2 -fvisibility=hidden -fno-exceptions -fno-rtti -Wall)
set_target_properties(AltverZMod PROPERTIES CXX_STANDARD 17)
# Static libc++ and static Dobby: the .so only needs liblog/libdl/libc/libm at runtime.
target_link_libraries(AltverZMod PRIVATE dobby_static log dl)
target_link_options(AltverZMod PRIVATE -static-libstdc++ -Wl,--gc-sections -Wl,--exclude-libs,ALL -Wl,-z,max-page-size=16384)
