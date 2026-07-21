cmake_minimum_required(VERSION 3.24)

project(
        order_matching_engine
        VERSION 0.1.0
        LANGUAGES CXX
)

option(OME_BUILD_TESTS "Build tests" ON)
option(OME_ENABLE_WARNINGS "Enable compiler warnings" ON)
option(OME_ENABLE_SANITIZERS "Enable sanitizers in supported builds" OFF)

add_library(ome_core
        src/book/order_book.cpp
        src/book/price_level.cpp
        src/matching/matching_engine.hpp
        src/matching/matching_engine.cpp
        src/utils/assert.hpp
)

add_library(ome::core ALIAS ome_core)

target_compile_features(ome_core
        PUBLIC
        cxx_std_23
)

target_include_directories(ome_core
        PUBLIC
        ${PROJECT_SOURCE_DIR}/src
)

if (OME_ENABLE_WARNINGS)
    target_compile_options(ome_core
            PRIVATE
            $<$<CXX_COMPILER_ID:GNU,Clang,AppleClang>:
            -Wall
            -Wextra
            -Wpedantic
            -Wconversion
            -Wsign-conversion
            -Wshadow
            >
            $<$<CXX_COMPILER_ID:MSVC>:
            /W4
            >
    )
endif()

if (OME_ENABLE_SANITIZERS)
    target_compile_options(ome_core
            PRIVATE
            $<$<CXX_COMPILER_ID:GNU,Clang,AppleClang>:
            -fsanitize=address,undefined
            -fno-omit-frame-pointer
            >
    )

    target_link_options(ome_core
            PRIVATE
            $<$<CXX_COMPILER_ID:GNU,Clang,AppleClang>:
            -fsanitize=address,undefined
            >
    )
endif()

if (OME_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()