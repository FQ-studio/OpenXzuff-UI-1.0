if(NOT DEFINED VOLT OR NOT DEFINED SOURCE OR NOT DEFINED OUTPUT)
    message(FATAL_ERROR "VOLT, SOURCE and OUTPUT are required")
endif()

file(REMOVE "${OUTPUT}")
execute_process(
    COMMAND "${VOLT}" "${SOURCE}" -o "${OUTPUT}"
    RESULT_VARIABLE compiler_result
    OUTPUT_VARIABLE compiler_stdout
    ERROR_VARIABLE compiler_stderr
)
if(NOT compiler_result EQUAL 0)
    message(FATAL_ERROR "Volt Compiler failed (${compiler_result}): ${compiler_stderr}${compiler_stdout}")
endif()
if(NOT EXISTS "${OUTPUT}")
    message(FATAL_ERROR "Volt Compiler reported success but produced no .exl file")
endif()

file(SIZE "${OUTPUT}" executable_size)
if(executable_size LESS 36)
    message(FATAL_ERROR "Invalid .exl size: ${executable_size} bytes")
endif()

# XZXEXE1\0, format v1, 32-byte header, RV64 architecture, Gravity ABI v1,
# and entry offset 32. All fields are little-endian.
file(READ "${OUTPUT}" header HEX LIMIT 24)
string(TOLOWER "${header}" header)
set(expected_prefix "585a58455845310001002000010001002000000000000000")
if(NOT header STREQUAL expected_prefix)
    message(FATAL_ERROR "Invalid Gravity .exl v1 header: ${header}")
endif()

file(READ "${OUTPUT}" code_size_hex HEX OFFSET 24 LIMIT 4)
string(TOLOWER "${code_size_hex}" code_size_hex)
if(code_size_hex STREQUAL "00000000")
    message(FATAL_ERROR ".exl container has an empty code payload")
endif()

message(STATUS "Validated Gravity .exl v1: ${executable_size} bytes, RV64, ABI v1")
