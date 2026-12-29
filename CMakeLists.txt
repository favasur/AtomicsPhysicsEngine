cmake_minimum_required(VERSION 3.20)
project(AtomicsSandbox LANGUAGES CXX)

# Headless sandbox module. The Linux engine is built here as well; the Windows game is built by native/build.bat.
include(CTest)
option(ATOMICS_BUILD_ENGINE "Build the Linux game engine" ON)
add_subdirectory(native/sandbox)
if(UNIX AND NOT APPLE AND ATOMICS_BUILD_ENGINE)
  add_subdirectory(native/engine)
endif()
