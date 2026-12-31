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

# Volt Lang compiler, CLI and shared Coder Checker.
add_executable(volt-compiler language/xzuff-go/compiler/xzuff_go.cpp)
target_compile_options(volt-compiler PRIVATE $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>)
add_test(NAME volt-compiler-codegen-self-test COMMAND volt-compiler --self-test)
add_test(NAME volt-compiler-help COMMAND volt-compiler --help)
add_test(NAME volt-compiler-version COMMAND volt-compiler --version)
add_test(NAME volt-compiler-target-list COMMAND volt-compiler --print-targets)

add_executable(volt language/xzuff-go/cli/xgo.cpp)
target_compile_options(volt PRIVATE $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>)

# VCook is the nickname of Volt Compiler; it is not a separate executable.
add_test(NAME volt-cli-help COMMAND volt --help)
add_test(NAME volt-cli-command-smoke
    COMMAND ${CMAKE_COMMAND}
        -DVOLT=$<TARGET_FILE:volt>
        -DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/CliSmoke
        -DPROJECT_PARENT=${CMAKE_CURRENT_BINARY_DIR}
        -DGAME_FIXTURE=${CMAKE_CURRENT_SOURCE_DIR}/language/volt-lang/game/tests/valid_3d.xl
        -P ${CMAKE_CURRENT_SOURCE_DIR}/language/xzuff-go/tests/xgo_cli_smoke.cmake
)
set_tests_properties(volt-cli-command-smoke PROPERTIES DEPENDS volt-cli-help)

# Volt Lang Game syntax parser and semantic validator.
add_executable(volt-game-check language/volt-lang/game/game_parser.cpp)
target_compile_options(volt-game-check PRIVATE $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>)
add_test(NAME volt-game-check-valid-2d
    COMMAND volt-game-check ${CMAKE_CURRENT_SOURCE_DIR}/language/volt-lang/game/tests/valid_2d.xl
)
add_test(NAME volt-game-check-valid-25d
    COMMAND volt-game-check ${CMAKE_CURRENT_SOURCE_DIR}/language/volt-lang/game/tests/valid_25d.xl
)
add_test(NAME volt-game-check-valid-3d
    COMMAND volt-game-check ${CMAKE_CURRENT_SOURCE_DIR}/language/volt-lang/game/tests/valid_3d.xl
)
add_test(NAME volt-game-check-rejects-2d-node-in-3d
    COMMAND volt-game-check ${CMAKE_CURRENT_SOURCE_DIR}/language/volt-lang/game/tests/invalid_mode.xl
)
set_tests_properties(volt-game-check-rejects-2d-node-in-3d PROPERTIES WILL_FAIL TRUE)

# Volt Lang Hardware syntax parser and cross-file declaration validator.
add_library(volt-hardware-frontend language/volt-lang/hardware/hardware_parser.cpp)
target_include_directories(volt-hardware-frontend PUBLIC
    language/volt-lang/hardware
    language/volt-lang/frontend
)
target_compile_options(volt-hardware-frontend PRIVATE $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>)
add_executable(volt-hardware-test language/volt-lang/hardware/hardware_parser_test.cpp)
target_link_libraries(volt-hardware-test PRIVATE volt-hardware-frontend)
target_compile_options(volt-hardware-test PRIVATE $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>)
add_test(NAME volt-hardware-parser-cross-file-validation COMMAND volt-hardware-test)

# Accepted Volt project main.vl syntax and project source checker.
add_library(volt-project-source language/volt-lang/project/project_source.cpp)
target_include_directories(volt-project-source PUBLIC
    language/volt-lang/project
    language/volt-lang/frontend
)
target_compile_options(volt-project-source PRIVATE $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>)
add_executable(volt-project-check language/volt-lang/project/project_check.cpp)
target_link_libraries(volt-project-check PRIVATE volt-project-source)
target_compile_options(volt-project-check PRIVATE $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>)
add_executable(volt-project-run language/volt-lang/project/project_run.cpp)
target_link_libraries(volt-project-run PRIVATE volt-project-source)
target_compile_options(volt-project-run PRIVATE $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>)
add_executable(volt-project-source-test language/volt-lang/project/project_source_test.cpp)
target_link_libraries(volt-project-source-test PRIVATE volt-project-source)
target_compile_options(volt-project-source-test PRIVATE $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>)
add_test(NAME volt-project-main-vl-syntax COMMAND volt-project-source-test)
add_dependencies(volt volt-project-check volt-project-run)

add_executable(volt-check language/xzuff-go/compiler/xzuff_go.cpp)
target_compile_definitions(volt-check PRIVATE XZUFF_CHECKER_MODE=1)
target_compile_options(volt-check PRIVATE $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>)
add_test(NAME volt-check-valid-source
    COMMAND volt-check ${CMAKE_CURRENT_SOURCE_DIR}/language/xzuff-go/tests/return_42.xl
)

add_test(NAME volt-check-structured-parser-diagnostic
    COMMAND ${CMAKE_COMMAND}
        -DVOLT_CHECK=$<TARGET_FILE:volt-check>
        -DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/ParserDiagnosticSmoke
        -P ${CMAKE_CURRENT_SOURCE_DIR}/language/xzuff-go/tests/parser_diagnostic_smoke.cmake
)

# Constant-expression regression coverage: precedence and unary operators.
add_test(NAME volt-check-operator-precedence
    COMMAND volt-check ${CMAKE_CURRENT_SOURCE_DIR}/language/xzuff-go/tests/return_precedence.xl
)
add_test(NAME volt-check-unary-negative
    COMMAND volt-check ${CMAKE_CURRENT_SOURCE_DIR}/language/xzuff-go/tests/return_unary_negative.xl
)

# Constant i32 expression parser: precedence, parentheses and diagnostics.
add_test(NAME volt-check-valid-arithmetic-expression
    COMMAND volt-check ${CMAKE_CURRENT_SOURCE_DIR}/language/xzuff-go/tests/return_expression.xl
)
add_test(NAME volt-check-rejects-division-by-zero
    COMMAND volt-check ${CMAKE_CURRENT_SOURCE_DIR}/language/xzuff-go/tests/expression_divide_zero.xl
)
set_tests_properties(volt-check-rejects-division-by-zero PROPERTIES WILL_FAIL TRUE)
add_test(NAME volt-check-rejects-arithmetic-overflow
    COMMAND volt-check ${CMAKE_CURRENT_SOURCE_DIR}/language/xzuff-go/tests/expression_overflow.xl
)
set_tests_properties(volt-check-rejects-arithmetic-overflow PROPERTIES WILL_FAIL TRUE)

# Volt Address Alias (VAA) parser and semantic validation.
add_test(NAME volt-vaa-valid-aliases
    COMMAND volt-check ${CMAKE_CURRENT_SOURCE_DIR}/language/xzuff-go/tests/vaa_valid.xl
)
add_test(NAME volt-vaa-rejects-circular-alias
    COMMAND volt-check ${CMAKE_CURRENT_SOURCE_DIR}/language/xzuff-go/tests/vaa_circular.xl
)
set_tests_properties(volt-vaa-rejects-circular-alias PROPERTIES WILL_FAIL TRUE)
add_test(NAME volt-vaa-rejects-unknown-alias
    COMMAND volt-check ${CMAKE_CURRENT_SOURCE_DIR}/language/xzuff-go/tests/vaa_unknown.xl
)
set_tests_properties(volt-vaa-rejects-unknown-alias PROPERTIES WILL_FAIL TRUE)
add_test(NAME volt-vaa-rejects-duplicate-name
    COMMAND volt-check ${CMAKE_CURRENT_SOURCE_DIR}/language/xzuff-go/tests/vaa_duplicate.xl
)
set_tests_properties(volt-vaa-rejects-duplicate-name PROPERTIES WILL_FAIL TRUE)
add_test(NAME volt-check-implicit-main-default
    COMMAND volt-check ${CMAKE_CURRENT_SOURCE_DIR}/language/xzuff-go/tests/main_default.xl
)
add_test(NAME volt-check-json-output
    COMMAND volt-check --json ${CMAKE_CURRENT_SOURCE_DIR}/language/xzuff-go/tests/return_42.xl
)
add_test(NAME volt-check-rejects-out-of-range-i32
    COMMAND volt-check ${CMAKE_CURRENT_SOURCE_DIR}/language/xzuff-go/tests/checker_invalid_i32.xl
)
set_tests_properties(volt-check-rejects-out-of-range-i32 PROPERTIES WILL_FAIL TRUE)

add_executable(xexe-loader-test tests/xexe_loader_test.cpp)
target_link_libraries(xexe-loader-test PRIVATE xzuff_os_base)
target_compile_options(xexe-loader-test PRIVATE $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>)
add_test(NAME gravity-xexe-validation COMMAND xexe-loader-test)

# End-to-end unary-negative expression compilation must produce exit status -42.
add_test(NAME volt-compile-unary-negative
    COMMAND volt-compiler
        --target rv64-unknown-gravity --emit=exl
        ${CMAKE_CURRENT_SOURCE_DIR}/language/xzuff-go/tests/return_unary_negative.xl
        -o ${CMAKE_CURRENT_BINARY_DIR}/return_unary_negative.exl
)
add_test(NAME volt-unary-negative-executable-validation
    COMMAND xexe-loader-test ${CMAKE_CURRENT_BINARY_DIR}/return_unary_negative.exl -42 expression
)
set_tests_properties(volt-unary-negative-executable-validation PROPERTIES DEPENDS volt-compile-unary-negative)

# End-to-end arithmetic expression compilation must produce exit status 42.
add_test(NAME volt-compile-arithmetic-expression
    COMMAND volt-compiler
        --target rv64-unknown-gravity --emit=exl
        ${CMAKE_CURRENT_SOURCE_DIR}/language/xzuff-go/tests/return_expression.xl
        -o ${CMAKE_CURRENT_BINARY_DIR}/return_expression.exl
)
add_test(NAME volt-arithmetic-expression-executable-validation
    COMMAND xexe-loader-test ${CMAKE_CURRENT_BINARY_DIR}/return_expression.exl 42 expression
)
set_tests_properties(volt-arithmetic-expression-executable-validation PROPERTIES DEPENDS volt-compile-arithmetic-expression)

# End-to-end constant division must emit the RV64 DIV instruction and return 42.
add_test(NAME volt-compile-division-expression
    COMMAND volt-compiler
        --target rv64-unknown-gravity --emit=exl
        ${CMAKE_CURRENT_SOURCE_DIR}/language/xzuff-go/tests/return_division.xl
        -o ${CMAKE_CURRENT_BINARY_DIR}/return_division.exl
)
add_test(NAME volt-division-expression-executable-validation
    COMMAND xexe-loader-test ${CMAKE_CURRENT_BINARY_DIR}/return_division.exl 42 division
)
set_tests_properties(volt-division-expression-executable-validation PROPERTIES DEPENDS volt-compile-division-expression)

# End-to-end check: compile Volt .xl source to a .exl executable and validate its payload.
add_test(NAME volt-compile-fixture
    COMMAND volt-compiler
        --target rv64-unknown-gravity --emit=exl
        ${CMAKE_CURRENT_SOURCE_DIR}/language/xzuff-go/tests/return_42.xl
        -o ${CMAKE_CURRENT_BINARY_DIR}/return_42.exl
)
add_test(NAME volt-executable-validation
    COMMAND xexe-loader-test ${CMAKE_CURRENT_BINARY_DIR}/return_42.exl 42
)
set_tests_properties(volt-executable-validation PROPERTIES DEPENDS volt-compile-fixture)

# Verify that the bare @main entry point emits the default i32 exit value 0.
add_test(NAME volt-compile-default-main
    COMMAND volt-compiler
        --target=rv64-gravity
        ${CMAKE_CURRENT_SOURCE_DIR}/language/xzuff-go/tests/main_default.xl
        -o ${CMAKE_CURRENT_BINARY_DIR}/default_main.exl
)
add_test(NAME volt-default-main-executable-validation
    COMMAND xexe-loader-test ${CMAKE_CURRENT_BINARY_DIR}/default_main.exl 0
)
set_tests_properties(volt-default-main-executable-validation PROPERTIES DEPENDS volt-compile-default-main)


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

# Volt semantic-analysis core (syntax-neutral infrastructure shared by language frontends).
add_library(volt-sema language/volt-lang/sema/semantic.cpp)
target_include_directories(volt-sema PUBLIC language/volt-lang/sema)
target_compile_options(volt-sema PRIVATE $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>)
target_link_libraries(volt-compiler PRIVATE volt-sema)
target_link_libraries(volt-check PRIVATE volt-sema)
add_executable(volt-sema-test language/volt-lang/sema/semantic_test.cpp)
target_link_libraries(volt-sema-test PRIVATE volt-sema)
target_compile_options(volt-sema-test PRIVATE $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>)
add_test(NAME volt-semantic-core COMMAND volt-sema-test)

# Shared Volt source lexer used by Basic and Game frontends.
add_executable(volt-lexer-test language/volt-lang/frontend/lexer_test.cpp)
target_include_directories(volt-lexer-test PRIVATE language/volt-lang/frontend)
target_compile_options(volt-lexer-test PRIVATE $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>)
add_test(NAME volt-shared-frontend-lexer COMMAND volt-lexer-test)

# Shared Volt AST model and structural regression tests.
add_executable(volt-ast-test language/volt-lang/frontend/ast_test.cpp)
target_include_directories(volt-ast-test PRIVATE language/volt-lang/frontend)
target_compile_options(volt-ast-test PRIVATE $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>)
add_test(NAME volt-shared-frontend-ast COMMAND volt-ast-test)

 
# Shared AST structural verifier and malformed-tree regression tests.
add_executable(volt-ast-validation-test language/volt-lang/frontend/ast_validation_test.cpp)
target_include_directories(volt-ast-validation-test PRIVATE language/volt-lang/frontend)
target_compile_options(volt-ast-validation-test PRIVATE $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>)
add_test(NAME volt-shared-frontend-ast-validation COMMAND volt-ast-validation-test)

# Volt typed intermediate representation and structural verifier.
add_library(volt-ir
    language/volt-lang/ir/ir.cpp
    language/volt-lang/ir/builder.cpp
    language/volt-lang/ir/format.cpp
)
target_include_directories(volt-ir PUBLIC language/volt-lang/ir)
target_compile_options(volt-ir PRIVATE $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>)
add_executable(volt-ir-test language/volt-lang/ir/ir_test.cpp)
target_link_libraries(volt-ir-test PRIVATE volt-ir)
target_compile_options(volt-ir-test PRIVATE $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>)
add_test(NAME volt-typed-ir-verifier COMMAND volt-ir-test)

# Typed IR builder and deterministic diagnostic formatter.
add_executable(volt-ir-builder-test language/volt-lang/ir/builder_test.cpp)
target_link_libraries(volt-ir-builder-test PRIVATE volt-ir)
target_compile_options(volt-ir-builder-test PRIVATE $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>)
add_test(NAME volt-typed-ir-builder-format COMMAND volt-ir-builder-test)

# Volt typed-IR optimization pipeline and regression coverage.
add_library(volt-ir-optimizer language/volt-lang/ir/optimizer.cpp)
target_include_directories(volt-ir-optimizer PUBLIC language/volt-lang/ir)
target_link_libraries(volt-ir-optimizer PUBLIC volt-ir)
target_compile_options(volt-ir-optimizer PRIVATE $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>)
add_executable(volt-ir-optimizer-test language/volt-lang/ir/optimizer_test.cpp)
target_link_libraries(volt-ir-optimizer-test PRIVATE volt-ir-optimizer)
target_compile_options(volt-ir-optimizer-test PRIVATE $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>)
add_test(NAME volt-typed-ir-optimization COMMAND volt-ir-optimizer-test)


# Shared frontend AST to verified typed-IR lowering bridge.
add_library(volt-ir-lowering language/volt-lang/ir/lowering.cpp)
target_include_directories(volt-ir-lowering PUBLIC
    language/volt-lang/ir
    language/volt-lang/frontend
)
target_link_libraries(volt-ir-lowering PUBLIC volt-ir)
target_compile_options(volt-ir-lowering PRIVATE $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>)

add_executable(volt-ir-lowering-test language/volt-lang/ir/lowering_test.cpp)
target_link_libraries(volt-ir-lowering-test PRIVATE volt-ir-lowering volt-ir-optimizer)
target_compile_options(volt-ir-lowering-test PRIVATE $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>)
add_test(NAME volt-typed-ir-ast-lowering COMMAND volt-ir-lowering-test)


# Production Volt Compiler and shared Coder Checker consume the common typed-IR pipeline.
target_link_libraries(volt-compiler PRIVATE volt-ir-lowering)
target_link_libraries(volt-check PRIVATE volt-ir-lowering)


# Volt Lang trusted in-process plugin SDK and lifecycle registry.
add_library(volt-plugin language/volt-lang/plugin/plugin.cpp)
target_include_directories(volt-plugin PUBLIC language/volt-lang/plugin)
target_compile_options(volt-plugin PRIVATE $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>)

add_executable(volt-plugin-test language/volt-lang/plugin/plugin_test.cpp)
target_link_libraries(volt-plugin-test PRIVATE volt-plugin)
target_compile_options(volt-plugin-test PRIVATE $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>)
add_test(NAME volt-plugin-host-contract COMMAND volt-plugin-test)

target_link_libraries(volt-compiler PRIVATE volt-plugin)
target_link_libraries(volt-check PRIVATE volt-plugin)


# End-to-end plugin dispatch test: a statically linked test plugin must receive compiler events.
add_executable(volt-compiler-plugin-test
    language/xzuff-go/compiler/xzuff_go.cpp
    language/volt-lang/plugin/plugin_probe.cpp
)
target_link_libraries(volt-compiler-plugin-test PRIVATE volt-sema volt-ir-lowering volt-plugin volt-basic-sema volt-module-resolver)
target_compile_options(volt-compiler-plugin-test PRIVATE $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>)
add_test(NAME volt-plugin-compiler-lifecycle
    COMMAND volt-compiler-plugin-test --check
        ${CMAKE_CURRENT_SOURCE_DIR}/language/xzuff-go/tests/return_42.xl
)
set_tests_properties(volt-plugin-compiler-lifecycle PROPERTIES
    PASS_REGULAR_EXPRESSION "PLUGIN-HOOK-OK"
)


# Volt module graph resolver: secure path lookup, transitive imports and cycle detection.
add_library(volt-module-resolver language/volt-lang/module/module_resolver.cpp)
target_include_directories(volt-module-resolver PUBLIC
    language/volt-lang/module
    language/volt-lang/frontend
)
target_link_libraries(volt-module-resolver PUBLIC volt-basic-frontend)
target_compile_options(volt-module-resolver PRIVATE $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>)

add_executable(volt-module-resolver-test language/volt-lang/module/module_resolver_test.cpp)
target_link_libraries(volt-module-resolver-test PRIVATE volt-module-resolver)
target_compile_options(volt-module-resolver-test PRIVATE $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>)
add_test(NAME volt-module-resolution-and-import-graph COMMAND volt-module-resolver-test)

# Volt Basic shared parser for module, declaration, function, control-flow and expression syntax.
add_library(volt-basic-frontend language/volt-lang/frontend/parser.cpp)
target_include_directories(volt-basic-frontend PUBLIC language/volt-lang/frontend)
target_compile_options(volt-basic-frontend PRIVATE $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>)

add_executable(volt-basic-parser-test language/volt-lang/frontend/parser_test.cpp)
target_link_libraries(volt-basic-parser-test PRIVATE volt-basic-frontend)
target_compile_options(volt-basic-parser-test PRIVATE $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>)
add_test(NAME volt-basic-parser-conformance COMMAND volt-basic-parser-test)


# Volt Basic semantic analysis over the shared AST and symbol/scope infrastructure.
add_library(volt-basic-sema language/volt-lang/sema/basic_semantic.cpp)
target_include_directories(volt-basic-sema PUBLIC
    language/volt-lang/sema
    language/volt-lang/frontend
)
target_link_libraries(volt-basic-sema PUBLIC volt-sema volt-basic-frontend)
target_compile_options(volt-basic-sema PRIVATE $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>)
target_link_libraries(volt-ir-lowering PUBLIC volt-basic-sema)

# Volt Basic AST to CFG lowering for the supported if/else return subset.
add_library(volt-ir-cfg-lowering language/volt-lang/ir/cfg_lowering.cpp)
target_include_directories(volt-ir-cfg-lowering PUBLIC
    language/volt-lang/ir
    language/volt-lang/frontend
    language/volt-lang/sema
)
target_link_libraries(volt-ir-cfg-lowering PUBLIC
    volt-ir-cfg
    volt-basic-frontend
    volt-basic-sema
)
target_compile_options(volt-ir-cfg-lowering PRIVATE $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>)

add_executable(volt-ir-cfg-lowering-test language/volt-lang/ir/cfg_lowering_test.cpp)
target_link_libraries(volt-ir-cfg-lowering-test PRIVATE volt-ir-cfg-lowering)
target_compile_options(volt-ir-cfg-lowering-test PRIVATE $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>)
add_test(NAME volt-basic-if-else-cfg-lowering COMMAND volt-ir-cfg-lowering-test)
target_link_libraries(volt-compiler PRIVATE volt-ir-cfg-lowering)
target_link_libraries(volt-check PRIVATE volt-ir-cfg-lowering)
target_link_libraries(volt-compiler-plugin-test PRIVATE volt-ir-cfg-lowering)

# End-to-end compilation of constant Basic if/else through verified CFG lowering.
add_test(NAME volt-compile-basic-if-else-true
    COMMAND volt-compiler --target rv64-unknown-gravity --emit=exl
        ${CMAKE_CURRENT_SOURCE_DIR}/language/xzuff-go/tests/basic_if_else_true.xl
        -o ${CMAKE_CURRENT_BINARY_DIR}/basic_if_else_true.exl
)
add_test(NAME volt-basic-if-else-true-executable-validation
    COMMAND xexe-loader-test ${CMAKE_CURRENT_BINARY_DIR}/basic_if_else_true.exl 42)
set_tests_properties(volt-basic-if-else-true-executable-validation PROPERTIES
    DEPENDS volt-compile-basic-if-else-true)

add_test(NAME volt-compile-basic-if-else-false
    COMMAND volt-compiler --target rv64-unknown-gravity --emit=exl
        ${CMAKE_CURRENT_SOURCE_DIR}/language/xzuff-go/tests/basic_if_else_false.xl
        -o ${CMAKE_CURRENT_BINARY_DIR}/basic_if_else_false.exl
)
add_test(NAME volt-basic-if-else-false-executable-validation
    COMMAND xexe-loader-test ${CMAKE_CURRENT_BINARY_DIR}/basic_if_else_false.exl 42)
set_tests_properties(volt-basic-if-else-false-executable-validation PROPERTIES
    DEPENDS volt-compile-basic-if-else-false)

add_test(NAME volt-compile-basic-if-else-arithmetic-condition
    COMMAND volt-compiler --target rv64-unknown-gravity --emit=exl
        ${CMAKE_CURRENT_SOURCE_DIR}/language/xzuff-go/tests/basic_if_else_arithmetic_condition.xl
        -o ${CMAKE_CURRENT_BINARY_DIR}/basic_if_else_arithmetic_condition.exl
)
add_test(NAME volt-basic-if-else-arithmetic-condition-executable-validation
    COMMAND xexe-loader-test ${CMAKE_CURRENT_BINARY_DIR}/basic_if_else_arithmetic_condition.exl 42)
set_tests_properties(volt-basic-if-else-arithmetic-condition-executable-validation PROPERTIES
    DEPENDS volt-compile-basic-if-else-arithmetic-condition)

# Both independent checker paths must accept the same constant if/else programs.
add_test(NAME volt-check-basic-if-else-true
    COMMAND volt-check ${CMAKE_CURRENT_SOURCE_DIR}/language/xzuff-go/tests/basic_if_else_true.xl)
add_test(NAME volt-check-basic-if-else-false
    COMMAND volt-check ${CMAKE_CURRENT_SOURCE_DIR}/language/xzuff-go/tests/basic_if_else_false.xl)
add_test(NAME volt-check-basic-if-else-arithmetic-condition
    COMMAND volt-check ${CMAKE_CURRENT_SOURCE_DIR}/language/xzuff-go/tests/basic_if_else_arithmetic_condition.xl)
add_test(NAME volt-compiler-check-basic-if-else-arithmetic-condition
    COMMAND volt-compiler --check
        ${CMAKE_CURRENT_SOURCE_DIR}/language/xzuff-go/tests/basic_if_else_arithmetic_condition.xl)

add_test(NAME volt-compile-basic-if-else-greater-condition
    COMMAND volt-compiler --target rv64-unknown-gravity --emit=exl
        ${CMAKE_CURRENT_SOURCE_DIR}/language/xzuff-go/tests/basic_if_else_greater_condition.xl
        -o ${CMAKE_CURRENT_BINARY_DIR}/basic_if_else_greater_condition.exl
)
add_test(NAME volt-basic-if-else-greater-condition-executable-validation
    COMMAND xexe-loader-test ${CMAKE_CURRENT_BINARY_DIR}/basic_if_else_greater_condition.exl 42)
set_tests_properties(volt-basic-if-else-greater-condition-executable-validation PROPERTIES
    DEPENDS volt-compile-basic-if-else-greater-condition)

add_test(NAME volt-compile-basic-if-else-not-equal-condition
    COMMAND volt-compiler --target rv64-unknown-gravity --emit=exl
        ${CMAKE_CURRENT_SOURCE_DIR}/language/xzuff-go/tests/basic_if_else_not_equal_condition.xl
        -o ${CMAKE_CURRENT_BINARY_DIR}/basic_if_else_not_equal_condition.exl)
add_test(NAME volt-basic-if-else-not-equal-condition-executable-validation
    COMMAND xexe-loader-test ${CMAKE_CURRENT_BINARY_DIR}/basic_if_else_not_equal_condition.exl 42)
set_tests_properties(volt-basic-if-else-not-equal-condition-executable-validation PROPERTIES
    DEPENDS volt-compile-basic-if-else-not-equal-condition)

add_test(NAME volt-compile-basic-if-else-less-equal-condition
    COMMAND volt-compiler --target rv64-unknown-gravity --emit=exl
        ${CMAKE_CURRENT_SOURCE_DIR}/language/xzuff-go/tests/basic_if_else_less_equal_condition.xl
        -o ${CMAKE_CURRENT_BINARY_DIR}/basic_if_else_less_equal_condition.exl)
add_test(NAME volt-basic-if-else-less-equal-condition-executable-validation
    COMMAND xexe-loader-test ${CMAKE_CURRENT_BINARY_DIR}/basic_if_else_less_equal_condition.exl 42)
set_tests_properties(volt-basic-if-else-less-equal-condition-executable-validation PROPERTIES
    DEPENDS volt-compile-basic-if-else-less-equal-condition)

add_test(NAME volt-compile-basic-if-else-greater-equal-condition
    COMMAND volt-compiler --target rv64-unknown-gravity --emit=exl
        ${CMAKE_CURRENT_SOURCE_DIR}/language/xzuff-go/tests/basic_if_else_greater_equal_condition.xl
        -o ${CMAKE_CURRENT_BINARY_DIR}/basic_if_else_greater_equal_condition.exl)
add_test(NAME volt-basic-if-else-greater-equal-condition-executable-validation
    COMMAND xexe-loader-test ${CMAKE_CURRENT_BINARY_DIR}/basic_if_else_greater_equal_condition.exl 42)
set_tests_properties(volt-basic-if-else-greater-equal-condition-executable-validation PROPERTIES
    DEPENDS volt-compile-basic-if-else-greater-equal-condition)

add_executable(volt-basic-sema-test language/volt-lang/sema/basic_semantic_test.cpp)
target_link_libraries(volt-basic-sema-test PRIVATE volt-basic-sema)
target_compile_options(volt-basic-sema-test PRIVATE $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>)
add_test(NAME volt-basic-semantic-analysis COMMAND volt-basic-sema-test)


# End-to-end Coder Checker coverage for parsed and semantically checked Volt Basic modules.
target_link_libraries(volt-check PRIVATE volt-basic-sema volt-module-resolver)

add_test(NAME volt-check-basic-module
    COMMAND volt-check ${CMAKE_CURRENT_SOURCE_DIR}/language/xzuff-go/tests/basic_module.xl
)
add_test(NAME volt-check-basic-rejects-immutable
    COMMAND volt-check --json ${CMAKE_CURRENT_SOURCE_DIR}/language/xzuff-go/tests/basic_immutable_error.xl
)
set_tests_properties(volt-check-basic-rejects-immutable PROPERTIES WILL_FAIL TRUE)

# The production compiler and Coder Checker must reject the same invalid Basic
# expression and preserve the stable semantic diagnostic across both paths.
add_test(NAME volt-basic-semantic-e2e-rejects-mixed-types
    COMMAND ${CMAKE_COMMAND}
        -DVOLT_COMPILER=$<TARGET_FILE:volt-compiler>
        -DVOLT_CHECK=$<TARGET_FILE:volt-check>
        -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/language/xzuff-go/tests/basic_semantic_invalid.xl
        -P ${CMAKE_CURRENT_SOURCE_DIR}/language/xzuff-go/tests/basic_semantic_e2e.cmake
)


# Compile a Basic module with global constants, local mutable values and pure function inlining.
add_test(NAME volt-compiler-basic-inline
    COMMAND volt-compiler
        ${CMAKE_CURRENT_SOURCE_DIR}/language/xzuff-go/tests/basic_compile.xl
        -o ${CMAKE_CURRENT_BINARY_DIR}/basic_compile.exl
)

add_test(NAME volt-compiler-basic-inline-executable-validation
    COMMAND xexe-loader-test ${CMAKE_CURRENT_BINARY_DIR}/basic_compile.exl 42)
set_tests_properties(volt-compiler-basic-inline-executable-validation PROPERTIES
    DEPENDS volt-compiler-basic-inline)

target_link_libraries(volt-compiler PRIVATE volt-basic-sema volt-module-resolver)


# Versioned C-compatible plugin boundary and adapter into the C++ host registry.
add_library(volt-plugin-abi language/volt-lang/plugin/plugin_abi_adapter.cpp)
target_include_directories(volt-plugin-abi PUBLIC language/volt-lang/plugin)
target_link_libraries(volt-plugin-abi PUBLIC volt-plugin)
target_compile_options(volt-plugin-abi PRIVATE $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>)
add_executable(volt-plugin-abi-test language/volt-lang/plugin/plugin_abi_test.cpp)
target_link_libraries(volt-plugin-abi-test PRIVATE volt-plugin-abi)
target_compile_options(volt-plugin-abi-test PRIVATE $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>)
add_test(NAME volt-plugin-c-abi-adapter COMMAND volt-plugin-abi-test)


# Control-flow graph IR with SSA phi nodes, dominance verification and deterministic formatting.
add_library(volt-ir-cfg language/volt-lang/ir/cfg.cpp)
target_include_directories(volt-ir-cfg PUBLIC language/volt-lang/ir)
target_link_libraries(volt-ir-cfg PUBLIC volt-ir)
target_compile_options(volt-ir-cfg PRIVATE $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>)
add_executable(volt-ir-cfg-test language/volt-lang/ir/cfg_test.cpp)
target_link_libraries(volt-ir-cfg-test PRIVATE volt-ir-cfg)
target_compile_options(volt-ir-cfg-test PRIVATE $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>)
add_test(NAME volt-control-flow-ir COMMAND volt-ir-cfg-test)


# Native dynamic plugin loading over the versioned C ABI.
add_library(volt-plugin-loader language/volt-lang/plugin/plugin_loader.cpp)
target_include_directories(volt-plugin-loader PUBLIC language/volt-lang/plugin)
target_link_libraries(volt-plugin-loader PUBLIC volt-plugin-abi ${CMAKE_DL_LIBS})
target_compile_options(volt-plugin-loader PRIVATE $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>)

add_library(volt-plugin-test-module MODULE language/volt-lang/plugin/plugin_dynamic_probe.cpp)
target_include_directories(volt-plugin-test-module PRIVATE language/volt-lang/plugin)
target_compile_options(volt-plugin-test-module PRIVATE $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>)

# A second native module deliberately throws from its C ABI event callback.
# The host must contain the exception and surface a stable diagnostic.
add_library(volt-plugin-throw-test-module MODULE language/volt-lang/plugin/plugin_dynamic_throw_probe.cpp)
target_include_directories(volt-plugin-throw-test-module PRIVATE language/volt-lang/plugin)
target_compile_options(volt-plugin-throw-test-module PRIVATE $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>)

add_executable(volt-plugin-dynamic-test language/volt-lang/plugin/plugin_dynamic_test.cpp)
target_link_libraries(volt-plugin-dynamic-test PRIVATE volt-plugin-loader)
target_compile_options(volt-plugin-dynamic-test PRIVATE $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>)
add_test(NAME volt-plugin-dynamic-loader
    COMMAND volt-plugin-dynamic-test
        $<TARGET_FILE:volt-plugin-test-module>
        $<TARGET_FILE:volt-plugin-throw-test-module>)

target_link_libraries(volt-compiler PRIVATE volt-plugin-loader)
target_link_libraries(volt-check PRIVATE volt-plugin-loader)
target_link_libraries(volt-compiler-plugin-test PRIVATE volt-plugin-loader)

add_test(NAME volt-compiler-dynamic-plugin
    COMMAND volt-compiler --check --plugin $<TARGET_FILE:volt-plugin-test-module>
        ${CMAKE_CURRENT_SOURCE_DIR}/language/xzuff-go/tests/return_42.xl)
set_tests_properties(volt-compiler-dynamic-plugin PROPERTIES
    PASS_REGULAR_EXPRESSION "DYN001")

# The real compiler must reject a source when a dynamically loaded C ABI
# plugin violates the no-exceptions callback contract, without crashing.
add_test(NAME volt-compiler-dynamic-plugin-exception
    COMMAND volt-compiler --check
        --plugin $<TARGET_FILE:volt-plugin-test-module>
        --plugin $<TARGET_FILE:volt-plugin-throw-test-module>
        ${CMAKE_CURRENT_SOURCE_DIR}/language/xzuff-go/tests/return_42.xl)
set_tests_properties(volt-compiler-dynamic-plugin-exception PROPERTIES
    WILL_FAIL TRUE)

# Cross-stage integration: exercise the dynamic plugin host on the full Basic
# frontend path in both Volt Compiler and Coder Checker, including failure
# containment when a native plugin violates the C ABI callback contract.
add_test(NAME volt-compiler-basic-dynamic-plugin
    COMMAND volt-compiler --check
        --plugin $<TARGET_FILE:volt-plugin-test-module>
        ${CMAKE_CURRENT_SOURCE_DIR}/language/xzuff-go/tests/basic_compile.xl)
set_tests_properties(volt-compiler-basic-dynamic-plugin PROPERTIES
    PASS_REGULAR_EXPRESSION "DYN001")

add_test(NAME volt-compiler-basic-dynamic-plugin-exception
    COMMAND volt-compiler --check
        --plugin $<TARGET_FILE:volt-plugin-throw-test-module>
        ${CMAKE_CURRENT_SOURCE_DIR}/language/xzuff-go/tests/basic_compile.xl)
set_tests_properties(volt-compiler-basic-dynamic-plugin-exception PROPERTIES
    WILL_FAIL TRUE)

add_test(NAME volt-check-basic-dynamic-plugin
    COMMAND volt-check --plugin $<TARGET_FILE:volt-plugin-test-module>
        ${CMAKE_CURRENT_SOURCE_DIR}/language/xzuff-go/tests/basic_module.xl)
set_tests_properties(volt-check-basic-dynamic-plugin PROPERTIES
    PASS_REGULAR_EXPRESSION "DYN001")

add_test(NAME volt-check-basic-dynamic-plugin-exception
    COMMAND volt-check --plugin $<TARGET_FILE:volt-plugin-throw-test-module>
        ${CMAKE_CURRENT_SOURCE_DIR}/language/xzuff-go/tests/basic_module.xl)
set_tests_properties(volt-check-basic-dynamic-plugin-exception PROPERTIES
    WILL_FAIL TRUE)

# Validate the emitted Gravity Kernel .exl container, not merely the compiler
# process exit code: magic, v1 header fields, RV64 architecture, ABI and code.
add_test(NAME volt-compiler-executable-container
    COMMAND ${CMAKE_COMMAND}
        -DVOLT=$<TARGET_FILE:volt-compiler>
        -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/language/xzuff-go/tests/return_42.xl
        -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/return_42_validation.exl
        -P ${CMAKE_CURRENT_SOURCE_DIR}/language/xzuff-go/tests/validate_exl.cmake)
