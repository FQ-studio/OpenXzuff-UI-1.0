if(NOT DEFINED VCOOK OR NOT DEFINED WORK_DIR OR NOT DEFINED PROJECT_PARENT)
  message(FATAL_ERROR "VCOOK, WORK_DIR and PROJECT_PARENT are required")
endif()

file(REMOVE_RECURSE "${WORK_DIR}")
execute_process(COMMAND "${VCOOK}" init VCookSmoke WORKING_DIRECTORY "${PROJECT_PARENT}"
  RESULT_VARIABLE init_result OUTPUT_VARIABLE init_out ERROR_VARIABLE init_err)
if(NOT init_result EQUAL 0)
  message(FATAL_ERROR "vcook init failed (${init_result})\n${init_out}\n${init_err}")
endif()

set(PROJECT_DIR "${PROJECT_PARENT}/VCookSmoke")
execute_process(COMMAND "${VCOOK}" configure "${PROJECT_DIR}"
  RESULT_VARIABLE configure_result OUTPUT_VARIABLE configure_out ERROR_VARIABLE configure_err)
if(NOT configure_result EQUAL 0)
  message(FATAL_ERROR "vcook configure failed (${configure_result})\n${configure_out}\n${configure_err}")
endif()

execute_process(COMMAND "${VCOOK}" build "${PROJECT_DIR}"
  RESULT_VARIABLE build_result OUTPUT_VARIABLE build_out ERROR_VARIABLE build_err)
if(NOT build_result EQUAL 0)
  message(FATAL_ERROR "vcook build failed (${build_result})\n${build_out}\n${build_err}")
endif()
if(NOT EXISTS "${PROJECT_DIR}/build/VCookSmoke.exl")
  message(FATAL_ERROR "vcook build did not create the expected .exl file")
endif()

execute_process(COMMAND "${VCOOK}" test "${PROJECT_DIR}"
  RESULT_VARIABLE test_result OUTPUT_VARIABLE test_out ERROR_VARIABLE test_err)
if(NOT test_result EQUAL 0)
  message(FATAL_ERROR "vcook test failed (${test_result})\n${test_out}\n${test_err}")
endif()

execute_process(COMMAND "${VCOOK}" clean "${PROJECT_DIR}"
  RESULT_VARIABLE clean_result OUTPUT_VARIABLE clean_out ERROR_VARIABLE clean_err)
if(NOT clean_result EQUAL 0)
  message(FATAL_ERROR "vcook clean failed (${clean_result})\n${clean_out}\n${clean_err}")
endif()
if(EXISTS "${PROJECT_DIR}/build")
  message(FATAL_ERROR "vcook clean did not remove the build directory")
endif()

file(REMOVE_RECURSE "${PROJECT_DIR}")
message(STATUS "VCook CLI smoke test: PASS (init/configure/build/test/clean)")
