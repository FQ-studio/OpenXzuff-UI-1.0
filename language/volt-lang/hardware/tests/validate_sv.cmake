if(NOT DEFINED GENERATED_SV OR NOT EXISTS "${GENERATED_SV}")
    message(FATAL_ERROR "Generated SystemVerilog output is missing")
endif()

file(READ "${GENERATED_SV}" SV_CONTENT)
foreach(REQUIRED_TEXT
    "(* blackbox *) module LPVDR_1"
    "(* blackbox *) module FQ_TS"
    "module FQ_Chip"
    "LPVDR_1 u_LPVDR_1();"
    "FQ_TS u_FQ_TS();"
    "`default_nettype none"
    "`default_nettype wire")
    string(FIND "${SV_CONTENT}" "${REQUIRED_TEXT}" FOUND_AT)
    if(FOUND_AT EQUAL -1)
        message(FATAL_ERROR "Generated SystemVerilog is missing: ${REQUIRED_TEXT}")
    endif()
endforeach()

message(STATUS "volt.hardware SystemVerilog structure verified")
