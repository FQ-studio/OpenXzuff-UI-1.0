cmake_minimum_required(VERSION 3.20)
project(ARTMinimal VERSION 0.1.0 LANGUAGES C CXX)

option(ART_MINIMAL_BUILD_TESTS "Build ART Minimal foundation tests" ON)

add_library(art_minimal STATIC
    runtime/runtime.cpp
    system_properties/properties.cpp
    api_level/api_level.cpp
)

target_include_directories(art_minimal PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_compile_features(art_minimal PUBLIC cxx_std_20)
target_compile_options(art_minimal PRIVATE
    $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Werror>
)

if(ART_MINIMAL_BUILD_TESTS)
    enable_testing()
    add_executable(art_minimal_foundation_test tests/foundation_test.cpp)
    target_link_libraries(art_minimal_foundation_test PRIVATE art_minimal)
    add_test(NAME art_minimal_foundation COMMAND art_minimal_foundation_test)
endif()
