add_executable(test_smoke test_smoke.cpp)
target_include_directories(test_smoke PRIVATE ../src/core)
add_test(NAME sdFormatSmokeTest COMMAND test_smoke)

add_test(
  NAME sdFormatCliTest
  COMMAND ${CMAKE_COMMAND} "-DPROGRAM=$<TARGET_FILE:sdFormat>" -P "${CMAKE_CURRENT_SOURCE_DIR}/test_cli.cmake"
)

add_executable(test_device_info
  test_device_info.cpp
  ../src/core/device_info.cpp
  ../src/impl/blockdev_${SDFORMAT_PLATFORM}.cpp
)
target_include_directories(test_device_info PRIVATE ../src/core)
add_test(NAME sdFormatDeviceInfoTest COMMAND test_device_info)

add_executable(test_speed_test test_speed_test.cpp ../src/core/speed_test.cpp)
target_include_directories(test_speed_test PRIVATE ../src/core)
add_test(NAME sdFormatSpeedTest COMMAND test_speed_test)
