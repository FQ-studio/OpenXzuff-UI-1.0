if(NOT DEFINED VOLT OR NOT DEFINED WORK_DIR OR NOT DEFINED PROJECT_PARENT)
  message(FATAL_ERROR "VOLT and WORK_DIR are required")
endif()

file(REMOVE_RECURSE "${WORK_DIR}")
execute_process(COMMAND "${VOLT}" create CliSmoke WORKING_DIRECTORY "${PROJECT_PARENT}"
  RESULT_VARIABLE create_result OUTPUT_VARIABLE create_out ERROR_VARIABLE create_err)
if(NOT create_result EQUAL 0)
  message(FATAL_ERROR "volt create failed (${create_result})\n${create_out}\n${create_err}")
endif()

execute_process(COMMAND "${VOLT}" check WORKING_DIRECTORY "${WORK_DIR}"
  RESULT_VARIABLE check_result OUTPUT_VARIABLE check_out ERROR_VARIABLE check_err)
if(NOT check_result EQUAL 0)
  message(FATAL_ERROR "volt check failed (${check_result})\n${check_out}\n${check_err}")
endif()

execute_process(COMMAND "${VOLT}" run WORKING_DIRECTORY "${WORK_DIR}"
  RESULT_VARIABLE run_result OUTPUT_VARIABLE run_out ERROR_VARIABLE run_err)
if(NOT run_result EQUAL 0)
  message(FATAL_ERROR "volt run failed (${run_result})\n${run_out}\n${run_err}")
endif()

execute_process(COMMAND "${VOLT}" build WORKING_DIRECTORY "${WORK_DIR}"
  RESULT_VARIABLE build_result OUTPUT_VARIABLE build_out ERROR_VARIABLE build_err)
if(NOT build_result EQUAL 0)
  message(FATAL_ERROR "volt build failed (${build_result})\n${build_out}\n${build_err}")
endif()

if(NOT EXISTS "${WORK_DIR}/build/CliSmoke.exl")
  message(FATAL_ERROR "volt build did not create the expected .exl")
endif()

if(NOT DEFINED GAME_FIXTURE OR NOT EXISTS "${GAME_FIXTURE}")
  message(FATAL_ERROR "GAME_FIXTURE is required for Volt Game CLI smoke test")
endif()
execute_process(COMMAND "${VOLT}" game check "${GAME_FIXTURE}" WORKING_DIRECTORY "${WORK_DIR}"
  RESULT_VARIABLE game_result OUTPUT_VARIABLE game_out ERROR_VARIABLE game_err)
if(NOT game_result EQUAL 0)
  message(FATAL_ERROR "volt game check failed (${game_result})\\n${game_out}\\n${game_err}")
endif()

file(WRITE "${WORK_DIR}/src/main.xl" "function main() returns i32 {\n    return 2147483648;\n}\n")
execute_process(COMMAND "${VOLT}" check WORKING_DIRECTORY "${WORK_DIR}"
  RESULT_VARIABLE bad_check_result OUTPUT_VARIABLE bad_check_out ERROR_VARIABLE bad_check_err)
if(bad_check_result EQUAL 0)
  message(FATAL_ERROR "Coder Checker accepted an out-of-range i32 unexpectedly")
endif()
if(bad_check_result EQUAL 2)
  message(FATAL_ERROR "volt check returned usage exit 2 instead of a source diagnostic\n${bad_check_out}\n${bad_check_err}")
endif()


# A project using the retired .xgo source extension must be rejected.
set(LEGACY_DIR "${PROJECT_PARENT}/LegacySourceReject")
file(REMOVE_RECURSE "${LEGACY_DIR}")
file(MAKE_DIRECTORY "${LEGACY_DIR}/src")
file(WRITE "${LEGACY_DIR}/volt.project" "name = \"LegacySourceReject\"\nsource = \"src/main.xgo\"\n")
file(WRITE "${LEGACY_DIR}/src/main.xgo" "function main() returns i32 {\n    return 0;\n}\n")
execute_process(COMMAND "${VOLT}" check WORKING_DIRECTORY "${LEGACY_DIR}"
  RESULT_VARIABLE legacy_result OUTPUT_VARIABLE legacy_out ERROR_VARIABLE legacy_err)
if(legacy_result EQUAL 0)
  message(FATAL_ERROR "Volt CLI accepted a retired .xgo source file")
endif()
file(REMOVE_RECURSE "${LEGACY_DIR}")

message(STATUS "volt CLI smoke test: PASS (.xl create/check/run/build; .xgo rejected)")
file(REMOVE_RECURSE "${WORK_DIR}")
