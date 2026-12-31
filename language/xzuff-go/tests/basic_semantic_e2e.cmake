if(NOT DEFINED VOLT_COMPILER OR NOT DEFINED VOLT_CHECK OR NOT DEFINED SOURCE)
  message(FATAL_ERROR "VOLT_COMPILER, VOLT_CHECK and SOURCE are required")
endif()

execute_process(
  COMMAND "${VOLT_COMPILER}" --check "${SOURCE}"
  RESULT_VARIABLE compiler_result
  OUTPUT_VARIABLE compiler_out
  ERROR_VARIABLE compiler_err
)
if(compiler_result EQUAL 0)
  message(FATAL_ERROR "Volt Compiler accepted mixed-type arithmetic unexpectedly")
endif()
set(compiler_text "${compiler_out}\n${compiler_err}")
if(NOT compiler_text MATCHES "VSEMA128")
  message(FATAL_ERROR "Volt Compiler did not surface VSEMA128\n${compiler_text}")
endif()

execute_process(
  COMMAND "${VOLT_CHECK}" --json "${SOURCE}"
  RESULT_VARIABLE checker_result
  OUTPUT_VARIABLE checker_out
  ERROR_VARIABLE checker_err
)
if(checker_result EQUAL 0)
  message(FATAL_ERROR "Coder Checker accepted mixed-type arithmetic unexpectedly")
endif()
set(checker_text "${checker_out}\n${checker_err}")
if(NOT checker_text MATCHES "VSEMA128")
  message(FATAL_ERROR "Coder Checker did not surface VSEMA128\n${checker_text}")
endif()
if(NOT checker_out MATCHES "\"ok\":false")
  message(FATAL_ERROR "Coder Checker JSON response did not mark the source invalid\n${checker_out}")
endif()

message(STATUS "Volt semantic end-to-end conformance: PASS (compiler and checker reject mixed types)")
