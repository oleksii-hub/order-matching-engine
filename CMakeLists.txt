cmake_minimum_required(VERSION 3.24)

project(
        order_matching_engine
        VERSION 0.1.0
        LANGUAGES CXX
)

option(OME_BUILD_TESTS "Build tests" ON)
option(OME_ENABLE_WARNINGS "Enable compiler warnings" ON)
option(OME_ENABLE_SANITIZERS "Enable sanitizers in supported builds" OFF)

# ---------------------------------------------------------------------------
# Sanitizers
#
# Deliberately applied at *directory* scope rather than per-target, so every
# translation unit in the build -- ome_core, ome_tests, and GoogleTest -- is
# instrumented. AddressSanitizer needs whole-program instrumentation: mixing
# instrumented code with a non-instrumented STL is the classic source of both
# false positives (container-overflow) and missed reports. Since most of this
# project is header-only, the code under test is compiled *into* ome_tests --
# instrumenting only ome_core would sanitize almost nothing.
#
# Must appear before add_library/add_subdirectory to take effect.
# ---------------------------------------------------------------------------
if (OME_ENABLE_SANITIZERS)
    if (CMAKE_CXX_COMPILER_ID MATCHES "^(GNU|Clang|AppleClang)$")
        add_compile_options(
                -fsanitize=address,undefined
                -fno-omit-frame-pointer
                -g
        )
        add_link_options(-fsanitize=address,undefined)
        message(STATUS "OME: AddressSanitizer + UndefinedBehaviorSanitizer enabled.")

    elseif (MSVC)
        # cl.exe ships AddressSanitizer only -- there is no UBSan for MSVC.
        # Use the clang-cl or a GNU/Clang toolchain if you need UBSan coverage.
        add_compile_options(/fsanitize=address)

        # /RTC1 is part of CMake's default Debug flags and is rejected outright
        # when combined with /fsanitize=address.
        string(REPLACE "/RTC1" "" CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG}")

        # ASan is incompatible with incremental linking.
        add_link_options(/INCREMENTAL:NO)

        message(STATUS "OME: AddressSanitizer enabled (MSVC provides no UBSan).")

    else ()
        message(WARNING
                "OME_ENABLE_SANITIZERS=ON but compiler '${CMAKE_CXX_COMPILER_ID}' "
                "has no sanitizer configuration; building WITHOUT sanitizers.")
    endif ()
endif ()

# ---------------------------------------------------------------------------
# Warning configuration
#
# Carried on an INTERFACE target so every first-party target can opt in with a
# single link. Linked PRIVATE by each consumer so the flags never propagate to
# third-party code (GoogleTest), which we do not want to police.
# ---------------------------------------------------------------------------
add_library(ome_warnings INTERFACE)
add_library(ome::warnings ALIAS ome_warnings)

if (OME_ENABLE_WARNINGS)
    target_compile_options(ome_warnings
            INTERFACE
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
            /permissive-        # enforce standards conformance
            /w14242             # conversion, possible loss of data
            /w14244             # conversion from 'type1' to 'type2'
            /w14254             # smaller bit-field type conversion
            /w14263             # member function does not override any base member
            /w14265             # class has virtual functions but no virtual destructor
            /w14287             # unsigned/negative constant mismatch
            /w14296             # comparison is always true/false
            /w14311             # pointer truncation
            /w14545             # expression before comma has no effect
            /w14546             # function call before comma has no effect
            /w14547             # operator before comma has no effect
            /w14549             # operator before comma has no effect
            /w14555             # expression has no effect
            /w14619             # unknown #pragma warning
            /w14640             # non-thread-safe static member construction
            /w14826             # sign-extended conversion
            /w14905             # wide string literal cast
            /w14906             # string literal cast
            /w14928             # illegal copy-initialization
            >
    )
endif ()

# ---------------------------------------------------------------------------
# Library
# ---------------------------------------------------------------------------
add_library(ome_core
        src/book/order_book.cpp
        src/matching/matching_engine.cpp
        src/book/price_level.cpp
        src/validation/order_validator.cpp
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

target_link_libraries(ome_core
        PRIVATE
        ome::warnings
)

if (OME_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif ()