cmake_minimum_required(VERSION 3.20)
project(AtomicsSandbox LANGUAGES CXX)

if(APPLE)
  enable_language(OBJCXX)
endif()

# Headless sandbox module. The Linux and macOS engines are built here as well; the Windows game is built by native/build.bat.
include(CTest)
option(ATOMICS_BUILD_ENGINE "Build the game engine on Linux and macOS" ON)
add_subdirectory(native/sandbox)
if(UNIX AND NOT ANDROID AND ATOMICS_BUILD_ENGINE)
  add_subdirectory(native/engine)
endif()
