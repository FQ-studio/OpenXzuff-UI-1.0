cmake_minimum_required(VERSION 3.20)
project(OpenXzuffUI VERSION 1.0.0 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
enable_testing()

add_library(xzuff_os_base
    Kernel/src/boot_contract.cpp
    Kernel/src/sbi.cpp
    Kernel/src/xexe_loader.cpp
    Kernel/src/syscall.cpp
    Kernel/arch/riscv64/trap_dispatch.cpp
    sys/src/service_registry.cpp
    gui/src/framebuffer.cpp
    drivers/serial/uart.cpp
)
target_include_directories(xzuff_os_base PUBLIC Kernel/include sys/include user/app/include gui/include drivers/serial)
target_compile_options(xzuff_os_base PRIVATE $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>)

add_executable(openxzuff-os-smoke tests/os_smoke.cpp)
target_link_libraries(openxzuff-os-smoke PRIVATE xzuff_os_base)
target_compile_options(openxzuff-os-smoke PRIVATE $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>)
add_test(NAME openxzuff-os-smoke COMMAND openxzuff-os-smoke)

# Volt Lang compiler: continuation of the original Xzuff Go compiler and RV64 backend.
add_executable(volt-compiler language/xzuff-go/compiler/xzuff_go.cpp)
target_compile_options(volt-compiler PRIVATE $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>)
add_test(NAME volt-compiler-codegen-self-test COMMAND volt-compiler --self-test)
# Legacy executable name remains available to old scripts and the current CLI.
add_executable(xzuff-go language/xzuff-go/compiler/xzuff_go.cpp)
target_compile_options(xzuff-go PRIVATE $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>)
add_test(NAME xzuff-go-compatibility-self-test COMMAND xzuff-go --self-test)

# Volt is the current CLI name. xgo remains as a compatibility executable.
add_executable(volt language/xzuff-go/cli/xgo.cpp)
target_compile_options(volt PRIVATE $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>)
add_executable(xgo language/xzuff-go/cli/xgo.cpp)
target_compile_options(xgo PRIVATE $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>)
add_test(NAME volt-cli-help COMMAND volt --help)
add_test(NAME xgo-cli-help COMMAND xgo --help)
add_test(NAME volt-cli-command-smoke
    COMMAND ${CMAKE_COMMAND}
        -DXGO=$<TARGET_FILE:volt>
        -DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/VoltCliSmoke
        -DPROJECT_PARENT=${CMAKE_CURRENT_BINARY_DIR}
        -P ${CMAKE_CURRENT_SOURCE_DIR}/language/xzuff-go/tests/xgo_cli_smoke.cmake
)
set_tests_properties(volt-cli-command-smoke PROPERTIES DEPENDS volt-cli-help)

# Coder Checker is built from the same lexer/parser as the compiler to prevent grammar drift.
add_executable(xzuff-check language/xzuff-go/compiler/xzuff_go.cpp)
target_compile_definitions(xzuff-check PRIVATE XZUFF_CHECKER_MODE=1)
target_compile_options(xzuff-check PRIVATE $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>)
add_test(NAME xzuff-check-valid-source
    COMMAND xzuff-check ${CMAKE_CURRENT_SOURCE_DIR}/language/xzuff-go/tests/return_42.xgo
)
add_test(NAME xzuff-check-json-output
    COMMAND xzuff-check --json ${CMAKE_CURRENT_SOURCE_DIR}/language/xzuff-go/tests/return_42.xgo
)
add_test(NAME xzuff-check-rejects-out-of-range-i32
    COMMAND xzuff-check ${CMAKE_CURRENT_SOURCE_DIR}/language/xzuff-go/tests/checker_invalid_i32.xgo
)
set_tests_properties(xzuff-check-rejects-out-of-range-i32 PROPERTIES WILL_FAIL TRUE)

add_executable(xexe-loader-test tests/xexe_loader_test.cpp)
target_link_libraries(xexe-loader-test PRIVATE xzuff_os_base)
target_compile_options(xexe-loader-test PRIVATE $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>)
add_test(NAME gravity-xexe-validation COMMAND xexe-loader-test)

# End-to-end check: compile the return_42 fixture, then validate its emitted .xexe.
add_test(NAME xzuff-go-compile-fixture
    COMMAND xzuff-go
        ${CMAKE_CURRENT_SOURCE_DIR}/language/xzuff-go/tests/return_42.xgo
        ${CMAKE_CURRENT_BINARY_DIR}/return_42.xexe
)
add_test(NAME xzuff-go-xexe-validation
    COMMAND xexe-loader-test ${CMAKE_CURRENT_BINARY_DIR}/return_42.xexe
)
set_tests_properties(xzuff-go-xexe-validation PROPERTIES DEPENDS xzuff-go-compile-fixture)


# SBI wrapper can be host-smoke-tested without executing privileged ecalls.
add_executable(sbi-smoke tests/sbi_smoke.cpp)
target_link_libraries(sbi-smoke PRIVATE xzuff_os_base)
target_compile_options(sbi-smoke PRIVATE $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>)
add_test(NAME gravity-sbi-wrapper-smoke COMMAND sbi-smoke)

add_executable(syscall-dispatch-test tests/syscall_dispatch_test.cpp)
target_link_libraries(syscall-dispatch-test PRIVATE xzuff_os_base)
target_compile_options(syscall-dispatch-test PRIVATE $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>)
add_test(NAME gravity-syscall-dispatch COMMAND syscall-dispatch-test)

add_executable(trap-frame-test tests/trap_frame_test.cpp)
target_include_directories(trap-frame-test PRIVATE Kernel/include)
target_compile_options(trap-frame-test PRIVATE $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>)
add_test(NAME gravity-rv64-trap-frame-layout COMMAND trap-frame-test)

add_executable(rv64-trap-dispatch-test tests/rv64_trap_dispatch_test.cpp)
target_link_libraries(rv64-trap-dispatch-test PRIVATE xzuff_os_base)
target_compile_options(rv64-trap-dispatch-test PRIVATE $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>)
add_test(NAME gravity-rv64-user-trap-dispatch COMMAND rv64-trap-dispatch-test)
