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
    sys/src/device.cpp
    gui/src/framebuffer.cpp
    drivers/serial/uart.cpp
)
target_include_directories(xzuff_os_base PUBLIC Kernel/include sys/include user/app/include gui/include drivers/serial)
target_compile_options(xzuff_os_base PRIVATE $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>)

add_executable(openxzuff-os-smoke tests/os_smoke.cpp)
target_link_libraries(openxzuff-os-smoke PRIVATE xzuff_os_base)
target_compile_options(openxzuff-os-smoke PRIVATE $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>)
add_test(NAME openxzuff-os-smoke COMMAND openxzuff-os-smoke)

# First Xzuff Go compiler milestone: a deliberately small, testable RV64 subset.
add_executable(xzuff-go language/xzuff-go/compiler/xzuff_go.cpp)
target_compile_options(xzuff-go PRIVATE $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>)
add_test(NAME xzuff-go-codegen-self-test COMMAND xzuff-go --self-test)

# User-facing Xzuff Go CLI. It dispatches check/run/build/create/delete commands.
add_executable(xgo language/xzuff-go/cli/xgo.cpp)
target_compile_options(xgo PRIVATE $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>)
add_test(NAME xgo-cli-help COMMAND xgo --help)
add_test(NAME xgo-cli-command-smoke
    COMMAND ${CMAKE_COMMAND}
        -DXGO=$<TARGET_FILE:xgo>
        -DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/CliSmoke
        -DPROJECT_PARENT=${CMAKE_CURRENT_BINARY_DIR}
        -P ${CMAKE_CURRENT_SOURCE_DIR}/language/xzuff-go/tests/xgo_cli_smoke.cmake
)
set_tests_properties(xgo-cli-command-smoke PROPERTIES DEPENDS xgo-cli-help)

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

# The actual U-mode adapter is part of RV64 userland builds only.
if(CMAKE_SYSTEM_PROCESSOR MATCHES "riscv64|riscv")
    add_library(xzfg_gravity_rv64_adapter STATIC
        win32-gaming/src/gravity_kernel_backend_rv64.cpp
    )
    target_include_directories(xzfg_gravity_rv64_adapter PUBLIC
        win32-gaming/include
        sdk/gravity/sysroot/usr/include
    )
    target_compile_options(xzfg_gravity_rv64_adapter PRIVATE
        $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>
    )
endif()

# Gravity-native Win32 Gaming host ABI: host-side contract tests.
# This validates the versioned boundary; it does not implement a kernel backend.
add_executable(win32-gravity-host-abi-test
    win32-gaming/tests/gravity_host_abi_test.cpp
)
target_include_directories(win32-gravity-host-abi-test PRIVATE
    win32-gaming/include
        sdk/gravity/sysroot/usr/include
)
target_compile_options(win32-gravity-host-abi-test PRIVATE
    $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>
)
add_test(NAME win32-gravity-host-abi-contract
    COMMAND win32-gravity-host-abi-test
)

# Host-only syscall-hook shim: exercises Yield and Exit policy hooks.
# The RV64 user adapter is compiled separately for the RISC-V target and
# enters the Rust trap/syscall path with real U-mode ecall instructions.
add_executable(win32-gravity-kernel-backend-test
    win32-gaming/src/gravity_kernel_backend.cpp
    win32-gaming/tests/gravity_kernel_backend_test.cpp
)
target_include_directories(win32-gravity-kernel-backend-test PRIVATE
    win32-gaming/include
        sdk/gravity/sysroot/usr/include
)
target_link_libraries(win32-gravity-kernel-backend-test PRIVATE xzuff_os_base)
target_compile_options(win32-gravity-kernel-backend-test PRIVATE
    $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>
)
add_test(NAME win32-gravity-kernel-backend-bridge
    COMMAND win32-gravity-kernel-backend-test
)

add_executable(rv64-trap-dispatch-test tests/rv64_trap_dispatch_test.cpp)
target_link_libraries(rv64-trap-dispatch-test PRIVATE xzuff_os_base)
target_compile_options(rv64-trap-dispatch-test PRIVATE $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>)
add_test(NAME gravity-rv64-user-trap-dispatch COMMAND rv64-trap-dispatch-test)


# Gravity AI: custom knowledge store, BM25 RAG and native quantized inference.
add_library(gravity-ai-native ai/gravity/src/knowledge.cpp ai/gravity/src/shared_knowledge_pack.cpp ai/gravity/src/gail.cpp ai/gravity/src/language_pattern.cpp ai/gravity/src/system_control.cpp)
target_include_directories(gravity-ai-native PUBLIC ai/gravity/include)
target_compile_options(gravity-ai-native PRIVATE $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>)
add_executable(gravity-ai-test ai/gravity/tests/gravity_ai_test.cpp)
target_link_libraries(gravity-ai-test PRIVATE gravity-ai-native)
target_compile_options(gravity-ai-test PRIVATE $<$<CXX_COMPILER_ID:GNU,Clang>:-UNDEBUG;-Wall;-Wextra;-Wpedantic;-Werror>)
add_test(NAME gravity-ai-sql-rag-native-inference COMMAND gravity-ai-test)

add_executable(gravity-gail-test ai/gravity/tests/gail_arithmetic_test.cpp)
target_link_libraries(gravity-gail-test PRIVATE gravity-ai-native)
target_compile_options(gravity-gail-test PRIVATE $<$<CXX_COMPILER_ID:GNU,Clang>:-UNDEBUG;-Wall;-Wextra;-Wpedantic;-Werror>)
add_test(NAME gravity-gail-arithmetic-sentence COMMAND gravity-gail-test)

add_executable(gravity-elf-to-gnb ai/gravity/tools/elf_to_gnb.cpp)
target_compile_options(gravity-elf-to-gnb PRIVATE $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>)

# Gravity multilingual language-pattern baseline and regression tests.
add_executable(gravity-language-pattern-test ai/gravity/tests/language_pattern_test.cpp)
target_link_libraries(gravity-language-pattern-test PRIVATE gravity-ai-native)
target_compile_options(gravity-language-pattern-test PRIVATE $<$<CXX_COMPILER_ID:GNU,Clang>:-UNDEBUG;-Wall;-Wextra;-Wpedantic;-Werror>)
add_test(NAME gravity-multilingual-language-patterns COMMAND gravity-language-pattern-test)

# Gravity AI system-control API: platform hooks, approval gating and one-shot execution.
add_executable(gravity-system-control-test ai/gravity/tests/system_control_test.cpp)
target_link_libraries(gravity-system-control-test PRIVATE gravity-ai-native)
target_compile_options(gravity-system-control-test PRIVATE $<$<CXX_COMPILER_ID:GNU,Clang>:-UNDEBUG;-Wall;-Wextra;-Wpedantic;-Werror>)
add_test(NAME gravity-ai-system-control-api COMMAND gravity-system-control-test)

# User-facing Gravity AI GAIL compiler/runtime CLI.
add_executable(gravity-gail ai/gravity/tools/gailc.cpp)
target_link_libraries(gravity-gail PRIVATE gravity-ai-native)
target_compile_options(gravity-gail PRIVATE $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>)
add_test(NAME gravity-gail-cli-help COMMAND gravity-gail --help)
add_test(NAME gravity-gail-cli-check
    COMMAND gravity-gail check ${CMAKE_CURRENT_SOURCE_DIR}/ai/gravity/examples/arithmetic.gxk
)
add_test(NAME gravity-gail-cli-run
    COMMAND gravity-gail run ${CMAKE_CURRENT_SOURCE_DIR}/ai/gravity/examples/arithmetic.gxk "6 * 7"
)
