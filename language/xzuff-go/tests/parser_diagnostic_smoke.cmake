if(NOT DEFINED VOLT_CHECK OR NOT DEFINED WORK_DIR)
  message(FATAL_ERROR "VOLT_CHECK and WORK_DIR are required")
endif()

file(MAKE_DIRECTORY "${WORK_DIR}")
set(INPUT_FILE "${WORK_DIR}/parser_diagnostic_invalid.xl")
file(WRITE "${INPUT_FILE}" "@main { return 7 + ; }\n")

execute_process(
  COMMAND "${VOLT_CHECK}" --json "${INPUT_FILE}"
  RESULT_VARIABLE result
  OUTPUT_VARIABLE output
  ERROR_VARIABLE error
)

if(result EQUAL 0)
  message(FATAL_ERROR "volt-check accepted malformed expression unexpectedly")
endif()
if(NOT output MATCHES "\"code\":\"VPARSE001\"")
  message(FATAL_ERROR "stable parser diagnostic code missing: ${output}\n${error}")
endif()
if(NOT output MATCHES "\"line\":1")
  message(FATAL_ERROR "parser diagnostic line missing or incorrect: ${output}")
endif()
if(NOT output MATCHES "\"column\":20")
  message(FATAL_ERROR "parser diagnostic column missing or incorrect: ${output}")
endif()

message(STATUS "Volt parser structured diagnostic: PASS")
file(REMOVE "${INPUT_FILE}")
