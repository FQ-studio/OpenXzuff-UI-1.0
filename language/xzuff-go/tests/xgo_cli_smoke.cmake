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

file(WRITE "${WORK_DIR}/src/main.xl" "@main returns i32 {\n    return 2147483648;\n}\n")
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
file(WRITE "${LEGACY_DIR}/src/main.xgo" "@main returns i32 {\n    return 0;\n}\n")
execute_process(COMMAND "${VOLT}" check WORKING_DIRECTORY "${LEGACY_DIR}"
  RESULT_VARIABLE legacy_result OUTPUT_VARIABLE legacy_out ERROR_VARIABLE legacy_err)
if(legacy_result EQUAL 0)
  message(FATAL_ERROR "Volt CLI accepted a retired .xgo source file")
endif()
file(REMOVE_RECURSE "${LEGACY_DIR}")

# The accepted project syntax uses "volt create project named" and main.vl.
set(ACCEPTED_PROJECT_DIR "${PROJECT_PARENT}/My Project")
file(REMOVE_RECURSE "${ACCEPTED_PROJECT_DIR}")
execute_process(
  COMMAND "${VOLT}" create project named "My Project"
  WORKING_DIRECTORY "${PROJECT_PARENT}"
  RESULT_VARIABLE accepted_create_result OUTPUT_VARIABLE accepted_create_out ERROR_VARIABLE accepted_create_err)
if(NOT accepted_create_result EQUAL 0)
  message(FATAL_ERROR "accepted project create syntax failed (${accepted_create_result})\n${accepted_create_out}\n${accepted_create_err}")
endif()
if(NOT EXISTS "${ACCEPTED_PROJECT_DIR}/src/main.vl")
  message(FATAL_ERROR "accepted project create syntax did not write src/main.vl")
endif()
execute_process(COMMAND "${VOLT}" check WORKING_DIRECTORY "${ACCEPTED_PROJECT_DIR}"
  RESULT_VARIABLE accepted_check_result OUTPUT_VARIABLE accepted_check_out ERROR_VARIABLE accepted_check_err)
if(NOT accepted_check_result EQUAL 0)
  message(FATAL_ERROR "accepted main.vl syntax check failed\n${accepted_check_out}\n${accepted_check_err}")
endif()
execute_process(COMMAND "${VOLT}" run WORKING_DIRECTORY "${ACCEPTED_PROJECT_DIR}"
  RESULT_VARIABLE accepted_run_result OUTPUT_VARIABLE accepted_run_out ERROR_VARIABLE accepted_run_err)
if(NOT accepted_run_result EQUAL 0)
  message(FATAL_ERROR "accepted main.vl smoke test failed\n${accepted_run_out}\n${accepted_run_err}")
endif()
if(NOT "${accepted_run_out}" MATCHES "Hello World")
  message(FATAL_ERROR "volt run did not execute main.vl print statement\n${accepted_run_out}\n${accepted_run_err}")
endif()

# Exercise escaped strings through the actual project runner, not only the parser.
file(WRITE "\${ACCEPTED_PROJECT_DIR}/src/main.vl"
  "@main {\n"
  "  import volt_lang;\n"
  "  import volt.ai;\n"
  "  import volt.hardware;\n"
  "  import volt.game;\n"
  "  export at storage/emulated/0/volt_lang/project/My_Project.xl\n"
  "}\n"
  "@code { print(\"line\\nnext\\t\\\"quoted\\\"\\\\tail\") }\n")
execute_process(COMMAND "\${VOLT}" run WORKING_DIRECTORY "\${ACCEPTED_PROJECT_DIR}"
  RESULT_VARIABLE escaped_run_result OUTPUT_VARIABLE escaped_run_out ERROR_VARIABLE escaped_run_err)
if(NOT escaped_run_result EQUAL 0)
  message(FATAL_ERROR "escaped main.vl print run failed\n\${escaped_run_out}\n\${escaped_run_err}")
endif()
set(expected_escaped_output "line\nnext\t\"quoted\"\\tail")
string(FIND "\${escaped_run_out}" "\${expected_escaped_output}" escaped_output_position)
if(escaped_output_position EQUAL -1)
  message(FATAL_ERROR "volt run did not decode escaped string output\n\${escaped_run_out}\n\${escaped_run_err}")
endif()

execute_process(COMMAND "${VOLT}" build WORKING_DIRECTORY "${ACCEPTED_PROJECT_DIR}"
  RESULT_VARIABLE accepted_build_result OUTPUT_VARIABLE accepted_build_out ERROR_VARIABLE accepted_build_err)
if(accepted_build_result EQUAL 0 OR NOT "${accepted_build_err}" MATCHES "code generation is not implemented")
  message(FATAL_ERROR "main.vl build must report the known codegen boundary\n${accepted_build_out}\n${accepted_build_err}")
endif()
file(REMOVE_RECURSE "${ACCEPTED_PROJECT_DIR}")

message(STATUS "volt CLI smoke test: PASS (.xl legacy and accepted main.vl project syntax; native @code codegen remains pending)")
file(REMOVE_RECURSE "${WORK_DIR}")
