function(check_help expected_result)
  execute_process(
    COMMAND "${PROGRAM}" ${ARGN}
    RESULT_VARIABLE result
    OUTPUT_VARIABLE output
    ERROR_VARIABLE error
  )
  if(NOT "${result}" STREQUAL "${expected_result}")
    message(FATAL_ERROR "Unexpected exit status for '${ARGN}': ${result}\n${error}")
  endif()
  string(FIND "${output}" "sdFormat [OPTIONS...] PATH" format_usage)
  if(format_usage EQUAL -1 OR
     NOT output MATCHES "Usage:" OR
     NOT output MATCHES "Formatting destroys existing data" OR
     NOT output MATCHES "does not securely erase data" OR
     NOT output MATCHES "--list" OR
     NOT output MATCHES "--info" OR
     NOT output MATCHES "--test" OR
     NOT output MATCHES "--info PATH" OR
     NOT output MATCHES "--test PATH" OR
     NOT output MATCHES "same PATH from --list" OR
     NOT output MATCHES "64 MiB" OR
     NOT output MATCHES "sudo" OR
     output MATCHES "DEVICE" OR
     output MATCHES "DIRECTORY" OR
     output MATCHES "--erase")
    message(FATAL_ERROR "Unexpected help for '${ARGN}':\n${output}")
  endif()
endfunction()

check_help(1)
check_help(0 --help)
check_help(1 --info)
check_help(1 --test)

execute_process(
  COMMAND "${PROGRAM}" --list
  RESULT_VARIABLE result
  OUTPUT_VARIABLE output
  ERROR_VARIABLE error
)
if(NOT result STREQUAL "0" OR
   NOT output MATCHES "(Identified SD cards|No SD cards found)" OR
   NOT output MATCHES "may not appear")
  message(FATAL_ERROR "Unable to list SD cards:\n${output}\n${error}")
endif()

foreach(options "--list;--info" "--list;--test" "--list;--force-fat32" "--list;not-a-device")
  execute_process(
    COMMAND "${PROGRAM}" ${options}
    RESULT_VARIABLE result
    OUTPUT_VARIABLE output
    ERROR_VARIABLE error
  )
  if(NOT result STREQUAL "1" OR NOT error MATCHES "--list cannot be combined")
    message(FATAL_ERROR "Conflicting list options were not rejected: ${options}\n${output}\n${error}")
  endif()
endforeach()

foreach(options "--test;--info" "--test;--label=" "--test;--force-fat32")
  execute_process(
    COMMAND "${PROGRAM}" ${options} "not-a-device"
    RESULT_VARIABLE result
    OUTPUT_VARIABLE output
    ERROR_VARIABLE error
  )
  if(NOT result STREQUAL "1" OR NOT error MATCHES "cannot be combined")
    message(FATAL_ERROR "Conflicting options were not rejected: ${options}\n${output}\n${error}")
  endif()
endforeach()

execute_process(
  COMMAND "${PROGRAM}" --test "${PROGRAM}"
  RESULT_VARIABLE result
  OUTPUT_VARIABLE output
  ERROR_VARIABLE error
)
if(NOT result STREQUAL "1" OR
   NOT error MATCHES "Cannot test" OR
   NOT error MATCHES "--list")
  message(FATAL_ERROR "Invalid test target did not provide guidance:\n${output}\n${error}")
endif()

execute_process(
  COMMAND "${PROGRAM}" --test "${CMAKE_CURRENT_BINARY_DIR}"
  RESULT_VARIABLE result
  OUTPUT_VARIABLE output
  ERROR_VARIABLE error
)
if(NOT result STREQUAL "0" OR
   NOT output MATCHES "with 64 MiB" OR
   NOT output MATCHES "Writing test data" OR
   NOT output MATCHES "Written: 16/64 MiB" OR
   NOT output MATCHES "Written: 64/64 MiB" OR
   NOT output MATCHES "Flushing test data" OR
   NOT output MATCHES "Reading and verifying test data" OR
   NOT output MATCHES "Read and verified: 16/64 MiB" OR
   NOT output MATCHES "Read and verified: 64/64 MiB" OR
   NOT output MATCHES "Removing temporary file" OR
   NOT output MATCHES "Data verification passed. Test file removed.")
  message(FATAL_ERROR "The 64 MiB speed test failed:\n${output}\n${error}")
endif()
string(REGEX MATCH "Temporary file: ([^\r\n]+)" temporary_file "${output}")
if(NOT temporary_file OR EXISTS "${CMAKE_MATCH_1}")
  message(FATAL_ERROR "Speed test did not report or remove its temporary file:\n${output}")
endif()
