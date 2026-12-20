# CMake generated Testfile for 
# Source directory: /Users/dgrau/GitHub/sdFormat/tests
# Build directory: /Users/dgrau/GitHub/sdFormat/build/tests
# 
# This file includes the relevant testing commands required for 
# testing this directory and lists subdirectories to be tested as well.
add_test(sdFormatSmokeTest "/Users/dgrau/GitHub/sdFormat/build/tests/test_smoke")
set_tests_properties(sdFormatSmokeTest PROPERTIES  _BACKTRACE_TRIPLES "/Users/dgrau/GitHub/sdFormat/tests/CMakeLists.txt;3;add_test;/Users/dgrau/GitHub/sdFormat/tests/CMakeLists.txt;0;")
add_test(sdFormatCliTest "/opt/homebrew/bin/cmake" "-DPROGRAM=/Users/dgrau/GitHub/sdFormat/build/sdFormat" "-P" "/Users/dgrau/GitHub/sdFormat/tests/test_cli.cmake")
set_tests_properties(sdFormatCliTest PROPERTIES  _BACKTRACE_TRIPLES "/Users/dgrau/GitHub/sdFormat/tests/CMakeLists.txt;5;add_test;/Users/dgrau/GitHub/sdFormat/tests/CMakeLists.txt;0;")
add_test(sdFormatCardListTest "/Users/dgrau/GitHub/sdFormat/build/tests/test_card_list")
set_tests_properties(sdFormatCardListTest PROPERTIES  _BACKTRACE_TRIPLES "/Users/dgrau/GitHub/sdFormat/tests/CMakeLists.txt;12;add_test;/Users/dgrau/GitHub/sdFormat/tests/CMakeLists.txt;0;")
add_test(sdFormatCardTargetTest "/Users/dgrau/GitHub/sdFormat/build/tests/test_card_target")
set_tests_properties(sdFormatCardTargetTest PROPERTIES  _BACKTRACE_TRIPLES "/Users/dgrau/GitHub/sdFormat/tests/CMakeLists.txt;16;add_test;/Users/dgrau/GitHub/sdFormat/tests/CMakeLists.txt;0;")
add_test(sdFormatDeviceInfoTest "/Users/dgrau/GitHub/sdFormat/build/tests/test_device_info")
set_tests_properties(sdFormatDeviceInfoTest PROPERTIES  _BACKTRACE_TRIPLES "/Users/dgrau/GitHub/sdFormat/tests/CMakeLists.txt;30;add_test;/Users/dgrau/GitHub/sdFormat/tests/CMakeLists.txt;0;")
add_test(sdFormatSpeedTest "/Users/dgrau/GitHub/sdFormat/build/tests/test_speed_test")
set_tests_properties(sdFormatSpeedTest PROPERTIES  _BACKTRACE_TRIPLES "/Users/dgrau/GitHub/sdFormat/tests/CMakeLists.txt;34;add_test;/Users/dgrau/GitHub/sdFormat/tests/CMakeLists.txt;0;")
