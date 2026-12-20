add_executable(test_smoke test_smoke.cpp)
target_include_directories(test_smoke PRIVATE ../src/core)
add_test(NAME sdFormatSmokeTest COMMAND test_smoke)

add_executable(test_buffered_writer test_buffered_writer.cpp ../src/core/buffered_fs_writer.cpp)
target_include_directories(test_buffered_writer PRIVATE ../src/core)
add_test(NAME sdFormatBufferedWriterTest COMMAND test_buffered_writer)

add_test(
  NAME sdFormatCliTest
  COMMAND ${CMAKE_COMMAND} "-DPROGRAM=$<TARGET_FILE:sdFormat>" -P "${CMAKE_CURRENT_SOURCE_DIR}/test_cli.cmake"
)

add_executable(test_card_list test_card_list.cpp ../src/core/card_list.cpp)
target_include_directories(test_card_list PRIVATE ../src/core)
add_test(NAME sdFormatCardListTest COMMAND test_card_list)

add_executable(test_card_target test_card_target.cpp ../src/core/card_target.cpp)
target_include_directories(test_card_target PRIVATE ../src/core)
add_test(NAME sdFormatCardTargetTest COMMAND test_card_target)

if(SDFORMAT_PLATFORM STREQUAL "linux")
  add_executable(test_card_list_linux test_card_list_linux.cpp ../src/impl/card_list_linux.cpp)
  target_include_directories(test_card_list_linux PRIVATE ../src/core ../src/impl)
  add_test(NAME sdFormatLinuxCardListTest COMMAND test_card_list_linux)
endif()

add_executable(test_device_info
  test_device_info.cpp
  ../src/core/device_info.cpp
  ../src/impl/blockdev_${SDFORMAT_PLATFORM}.cpp
)
target_include_directories(test_device_info PRIVATE ../src/core)
if(SDFORMAT_PLATFORM STREQUAL "macos")
  target_sources(test_device_info PRIVATE ../src/impl/card_list_macos.cpp ../src/impl/mac_disk_guard.cpp)
  target_link_libraries(test_device_info PRIVATE "-framework IOKit" "-framework CoreFoundation" "-framework DiskArbitration")
endif()
add_test(NAME sdFormatDeviceInfoTest COMMAND test_device_info)

add_executable(test_speed_test test_speed_test.cpp ../src/core/speed_test.cpp)
target_include_directories(test_speed_test PRIVATE ../src/core)
add_test(NAME sdFormatSpeedTest COMMAND test_speed_test)
