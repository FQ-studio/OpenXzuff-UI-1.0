cmake_minimum_required(VERSION 3.20)
project(ARTMinimal VERSION 0.2.0 LANGUAGES C CXX)

option(ART_MINIMAL_BUILD_TESTS "Build ART Minimal tests" ON)

add_library(art_minimal STATIC
    runtime/runtime.cpp
    system_properties/properties.cpp
    api_level/api_level.cpp
    dex/interpreter.cpp
    dex/verifier.cpp
    dex/execution.cpp
    dex/file.cpp
    gc/heap.cpp
    libcore/string.cpp
    package/apk_inspector.cpp
    package/apk_signature_block.cpp
    package/binary_manifest.cpp
)

target_include_directories(art_minimal PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_features(art_minimal PUBLIC cxx_std_20)
target_compile_options(art_minimal PRIVATE
    $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>
)

if(ART_MINIMAL_BUILD_TESTS)
    enable_testing()
    add_executable(art_minimal_foundation_test tests/foundation_test.cpp)
    target_link_libraries(art_minimal_foundation_test PRIVATE art_minimal)
    add_test(NAME art_minimal_foundation COMMAND art_minimal_foundation_test)
    add_executable(art_minimal_execution_test tests/execution_test.cpp)
    target_link_libraries(art_minimal_execution_test PRIVATE art_minimal)
    add_test(NAME art_minimal_execution COMMAND art_minimal_execution_test)
    add_executable(art_minimal_dex_verifier_test tests/dex_verifier_test.cpp)
    target_link_libraries(art_minimal_dex_verifier_test PRIVATE art_minimal)
    add_test(NAME art_minimal_dex_verifier COMMAND art_minimal_dex_verifier_test)
    add_executable(art_minimal_dex_parser_test tests/dex_parser_test.cpp)
    target_link_libraries(art_minimal_dex_parser_test PRIVATE art_minimal)
    add_test(NAME art_minimal_dex_parser COMMAND art_minimal_dex_parser_test)
    add_executable(art_minimal_binary_manifest_test tests/binary_manifest_test.cpp)
    target_link_libraries(art_minimal_binary_manifest_test PRIVATE art_minimal)
    add_test(NAME art_minimal_binary_manifest COMMAND art_minimal_binary_manifest_test)
    add_executable(art_minimal_apk_inspector_test tests/apk_inspector_test.cpp)
    target_link_libraries(art_minimal_apk_inspector_test PRIVATE art_minimal)
    add_test(NAME art_minimal_apk_inspector COMMAND art_minimal_apk_inspector_test)
endif()
