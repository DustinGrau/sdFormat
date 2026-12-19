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
  if(NOT output MATCHES "Usage: sdFormat" OR
     NOT output MATCHES "Formatting destroys existing data" OR
     NOT output MATCHES "does not securely erase data" OR
     output MATCHES "--erase")
    message(FATAL_ERROR "Unexpected help for '${ARGN}':\n${output}")
  endif()
endfunction()

check_help(1)
check_help(0 --help)
check_help(1 -e trim)
check_help(1 --erase trim)
check_help(1 --erase=secure)
