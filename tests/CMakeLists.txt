add_executable(test_smoke test_smoke.cpp)
target_include_directories(test_smoke PRIVATE ../src/core)
add_test(NAME sdFormatSmokeTest COMMAND test_smoke)
