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
     NOT output MATCHES "--json" OR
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

if(CMAKE_HOST_APPLE)
  execute_process(
    COMMAND "${PROGRAM}" --verbose --unmount --expected-media-id 123 "${PROGRAM}"
    RESULT_VARIABLE result
    OUTPUT_VARIABLE output
    ERROR_VARIABLE error
  )
  if("${result}" STREQUAL "0" OR
     NOT error MATCHES "Formatting requires a whole-card path" OR
     error MATCHES "Unmounting the card")
    message(FATAL_ERROR "An invalid target reached macOS unmounting:\n${output}\n${error}")
  endif()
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

if(CMAKE_VERSION VERSION_GREATER_EQUAL "3.19")
  function(check_json expected_command expected_ok expected_exit)
    execute_process(
      COMMAND "${PROGRAM}" ${ARGN}
      RESULT_VARIABLE result
      OUTPUT_VARIABLE output
      ERROR_VARIABLE error
    )
    string(JSON command ERROR_VARIABLE json_error GET "${output}" command)
    if(json_error OR NOT "${command}" STREQUAL "${expected_command}" OR
       NOT "${result}" STREQUAL "${expected_exit}")
      message(FATAL_ERROR "Invalid JSON or exit status for '${ARGN}':\n${output}\n${error}\n${json_error}")
    endif()
    string(JSON version GET "${output}" schema_version)
    string(JSON ok GET "${output}" ok)
    string(JSON warnings_type TYPE "${output}" warnings)
    if(NOT version EQUAL 1 OR NOT "${ok}" STREQUAL "${expected_ok}" OR
       NOT warnings_type STREQUAL "ARRAY")
      message(FATAL_ERROR "Unexpected JSON envelope for '${ARGN}':\n${output}")
    endif()
    set(json_output "${output}" PARENT_SCOPE)
  endfunction()

  check_json(list ON 0 --list --json)
  string(JSON cards_type TYPE "${json_output}" cards)
  if(NOT cards_type STREQUAL "ARRAY")
    message(FATAL_ERROR "List JSON did not contain cards: ${json_output}")
  endif()

  check_json(info ON 0 --json --info "${PROGRAM}")
  string(JSON capacity_type TYPE "${json_output}" capacity_bytes)
  string(JSON partitions_type TYPE "${json_output}" partitions)
  if(NOT capacity_type STREQUAL "NUMBER" OR NOT partitions_type STREQUAL "ARRAY")
    message(FATAL_ERROR "Info JSON has unexpected fields: ${json_output}")
  endif()

  check_json(test ON 0 --test "${CMAKE_CURRENT_BINARY_DIR}" --json)
  string(JSON bytes GET "${json_output}" bytes_tested)
  string(JSON write_type TYPE "${json_output}" write_mib_per_second)
  string(JSON verified GET "${json_output}" verification_passed)
  string(JSON removed GET "${json_output}" temporary_file_removed)
  if(NOT bytes EQUAL 67108864 OR NOT write_type STREQUAL "NUMBER" OR
     NOT verified OR NOT removed OR json_output MATCHES "Writing test data")
    message(FATAL_ERROR "Test JSON has unexpected fields: ${json_output}")
  endif()

  check_json(test OFF 1 --json --test "${PROGRAM}")
  string(JSON error_code GET "${json_output}" error code)
  if(NOT error_code STREQUAL "invalid_test_target")
    message(FATAL_ERROR "Test failure did not have a stable error code: ${json_output}")
  endif()

  execute_process(
    COMMAND "${PROGRAM}" --info "sdformat-nonexistent-json-target" --json
    RESULT_VARIABLE result
    OUTPUT_VARIABLE output
    ERROR_VARIABLE error
  )
  string(JSON ok ERROR_VARIABLE json_error GET "${output}" ok)
  string(JSON error_code ERROR_VARIABLE code_error GET "${output}" error code)
  if("${result}" STREQUAL "0" OR json_error OR code_error OR ok OR
     NOT error_code MATCHES "^(target_resolution_failed|open_failed)$")
    message(FATAL_ERROR "Info failure did not produce JSON: ${output}\n${error}")
  endif()

  check_json(unknown OFF 1 --json "${PROGRAM}")
  string(JSON error_code GET "${json_output}" error code)
  if(NOT error_code STREQUAL "invalid_arguments")
    message(FATAL_ERROR "Formatting with JSON was not rejected: ${json_output}")
  endif()
endif()
