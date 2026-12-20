cmake_minimum_required(VERSION 3.16)
project(sdFormat VERSION 2.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(UNIX AND NOT APPLE)
  set(SDFORMAT_PLATFORM linux)
elseif(APPLE)
  set(SDFORMAT_PLATFORM macos)
elseif(WIN32)
  set(SDFORMAT_PLATFORM windows)
else()
  message(FATAL_ERROR "Unsupported platform")
endif()

message(STATUS "Building sdFormat for ${SDFORMAT_PLATFORM}")

set(CORE_SOURCES
  src/core/buffered_fs_writer.cpp
  src/core/card_list.cpp
  src/core/card_target.cpp
  src/core/device_info.cpp
  src/core/exfat.cpp
  src/core/fat.cpp
  src/core/format.cpp
  src/core/mbr.cpp
  src/core/speed_test.cpp
  src/core/verbose_printf.cpp
  src/core/vol_label.cpp
)

if(SDFORMAT_PLATFORM STREQUAL "linux")
  list(APPEND PLATFORM_SOURCES src/impl/blockdev_linux.cpp src/impl/card_list_linux.cpp src/impl/privileges_linux.cpp)
elseif(SDFORMAT_PLATFORM STREQUAL "windows")
  list(APPEND PLATFORM_SOURCES src/impl/blockdev_windows.cpp src/impl/card_list_windows.cpp src/impl/privileges_windows.cpp)
elseif(SDFORMAT_PLATFORM STREQUAL "macos")
  list(APPEND PLATFORM_SOURCES src/impl/blockdev_macos.cpp src/impl/card_list_macos.cpp src/impl/mac_disk_guard.cpp src/impl/privileges_macos.cpp)
endif()

add_executable(sdFormat
  src/main.cpp
  ${CORE_SOURCES}
  ${PLATFORM_SOURCES}
)

target_include_directories(sdFormat PRIVATE src/core src/platform)

if(SDFORMAT_PLATFORM STREQUAL "linux")
  target_compile_definitions(sdFormat PRIVATE SDFORMAT_LINUX=1)
elseif(SDFORMAT_PLATFORM STREQUAL "windows")
  # Windows version macros: Set to Windows 7 (0x0601) to ensure the Standard Library
  # and Windows headers use only APIs available in Windows 7+. Without these defines,
  # the STL defaults to the latest Windows version and may pull in newer APIs like
  # CreateFile2 (Windows 8+), breaking compatibility with Windows 7.
  target_compile_definitions(sdFormat PRIVATE SDFORMAT_WINDOWS=1 _WIN32_WINNT=0x0601 WINVER=0x0601)
  target_link_libraries(sdFormat PRIVATE setupapi)
  if(MSVC)
    target_compile_options(sdFormat PRIVATE /W4)
  else()
    target_compile_options(sdFormat PRIVATE -Wall -Wextra)
  endif()
elseif(SDFORMAT_PLATFORM STREQUAL "macos")
  target_compile_definitions(sdFormat PRIVATE SDFORMAT_MACOS=1)
  target_link_libraries(sdFormat PRIVATE "-framework IOKit" "-framework CoreFoundation" "-framework DiskArbitration")
endif()

include(CTest)
if(BUILD_TESTING)
  add_subdirectory(tests)
endif()
