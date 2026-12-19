add_executable(test_smoke test_smoke.cpp)
target_include_directories(test_smoke PRIVATE ../src/core)
add_test(NAME sdFormatSmokeTest COMMAND test_smoke)

add_test(
  NAME sdFormatCliTest
  COMMAND ${CMAKE_COMMAND} "-DPROGRAM=$<TARGET_FILE:sdFormat>" -P "${CMAKE_CURRENT_SOURCE_DIR}/test_cli.cmake"
)
