cmake_minimum_required(VERSION 3.24)

# ---------------------------------------------------------------------------
# Compiler selection (Linux, before project())
#
# This project needs GCC 14+ (see the compiler floor below). Ubuntu 24.04 still
# ships GCC 13 as the default 'c++', and IDEs -- CLion in particular -- invoke
# CMake with no CXX in the environment, so they silently pick that default and
# fail where a shell with CXX=g++-14 succeeds.
#
# If the user has expressed no preference and the default 'c++' is a too-old
# GCC, reach for the newest supported g++-N on PATH instead (the NAMES list
# below is checked in order; extend it when a new GCC ships). An explicit CXX or
# -DCMAKE_CXX_COMPILER always wins, and nothing here runs off Linux, so the
# MSVC build is untouched. This cannot live in CMakePresets.json: cacheVariables
# cannot be made conditional, and a preset inheriting a false-condition preset
# is itself disabled.
# ---------------------------------------------------------------------------
if (CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux"
        AND NOT DEFINED CMAKE_CXX_COMPILER
        AND NOT DEFINED ENV{CXX})

    execute_process(
            COMMAND c++ -dumpfullversion
            OUTPUT_VARIABLE ome_default_cxx_version
            OUTPUT_STRIP_TRAILING_WHITESPACE
            ERROR_QUIET
            RESULT_VARIABLE ome_default_cxx_probe
    )

    # A non-zero result means 'c++' is absent or isn't GCC (clang rejects
    # -dumpfullversion). Either way there is nothing to correct -- leave the
    # choice alone and let the floor check below report any real problem.
    if (ome_default_cxx_probe EQUAL 0 AND ome_default_cxx_version VERSION_LESS 14)
        find_program(ome_modern_gxx NAMES g++-17 g++-16 g++-15 g++-14)

        if (ome_modern_gxx)
            # Must be a CACHE entry, not a normal variable: project() does not
            # persist a normal CMAKE_CXX_COMPILER, so the choice would be absent
            # from CMakeCache.txt and silently re-derived on every reconfigure.
            # No FORCE -- a -D on the command line populates the cache before
            # this runs, and the guard above already yields to it.
            set(CMAKE_CXX_COMPILER "${ome_modern_gxx}" CACHE FILEPATH
                    "C++ compiler selected by OME (default 'c++' was too old)")
            message(STATUS
                    "OME: default 'c++' is GCC ${ome_default_cxx_version}, which cannot "
                    "build this project; using ${ome_modern_gxx} instead.")
        endif ()
    endif ()
endif ()

project(
        order_matching_engine
        VERSION 2.0.0
        LANGUAGES CXX
)

# ---------------------------------------------------------------------------
# Compiler floor
#
# The book uses C++23 explicit object parameters ("deducing this", P0847R7),
# which GCC did not implement until 14. GCC 13 does not merely warn -- it fails
# to parse the declaration, and every call site then reports a misleading
# cascade error. Fail here instead, with the actual reason.
#
# Reaching this on Linux means the selection block above found no g++-14/15 to
# substitute, or that this compiler was requested explicitly.
# ---------------------------------------------------------------------------
if (CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND CMAKE_CXX_COMPILER_VERSION VERSION_LESS 14)
    message(FATAL_ERROR
            "GCC ${CMAKE_CXX_COMPILER_VERSION} (${CMAKE_CXX_COMPILER}) is too old: this "
            "project uses C++23 explicit object parameters ('deducing this'), which "
            "need GCC 14+. Install a newer compiler (on Ubuntu: sudo apt install "
            "g++-14) and re-configure with --fresh, or point CXX at one you have.")
endif ()

option(OME_BUILD_TESTS "Build tests" ON)
option(OME_BUILD_BENCHMARKS "Build the performance measurement programs" OFF)
option(OME_ENABLE_WARNINGS "Enable compiler warnings" ON)
option(OME_ENABLE_SANITIZERS "Enable sanitizers in supported builds" OFF)

# Off by default on purpose. -Werror in the default build means a newer compiler
# can break the build for someone who changed nothing -- a warning that is not
# their bug. Strict warnings always, fatal warnings only where the project
# controls the toolchain: the `ci` preset turns this on.
option(OME_WARNINGS_AS_ERRORS "Treat warnings as errors (intended for CI)" OFF)

# ---------------------------------------------------------------------------
# Assertions
#
# Defaults ON, including in Release
# ---------------------------------------------------------------------------
option(OME_FORCE_ASSERTS "Keep OME_ASSERT live even where NDEBUG is defined" ON)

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
            -Wundef                 # a misspelled macro in #if silently evaluates to 0
            -Wold-style-cast        # C casts bypass the strong types without a trace
            -Wcast-qual
            -Wimplicit-fallthrough
            -Wformat=2
            -Wnon-virtual-dtor
            -Woverloaded-virtual
            >
            # The same two checks are spelled differently by each compiler:
            # plain -Wcast-align is a no-op on x86 under GCC, and Clang's
            # -Wmissing-declarations is an unrelated warning.
            $<$<CXX_COMPILER_ID:GNU>:
            -Wcast-align=strict
            -Wmissing-declarations  # a helper that is neither declared nor file-local
            -Wduplicated-cond
            -Wduplicated-branches
            -Wlogical-op
            >
            $<$<CXX_COMPILER_ID:Clang,AppleClang>:
            -Wcast-align
            -Wmissing-prototypes    # a helper that is neither declared nor file-local
            >
            $<$<CXX_COMPILER_ID:MSVC>:
            /W4
            /permissive-        # enforce standards conformance
            /w14062             # enumerator not handled in a switch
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

    if (OME_WARNINGS_AS_ERRORS)
        target_compile_options(ome_warnings
                INTERFACE
                $<$<CXX_COMPILER_ID:GNU,Clang,AppleClang>:-Werror>
                $<$<CXX_COMPILER_ID:MSVC>:/WX>
        )
        message(STATUS "OME: warnings are errors.")
    endif ()
endif ()

# ---------------------------------------------------------------------------
# Library
# ---------------------------------------------------------------------------
set(OME_CORE_SOURCES
        src/book/order_book.cpp
        src/matching/matching_engine.cpp
        src/validation/order_validator.cpp
)

add_library(ome_core ${OME_CORE_SOURCES})

add_library(ome::core ALIAS ome_core)

target_compile_features(ome_core
        PUBLIC
        cxx_std_23
)

target_include_directories(ome_core
        PUBLIC
        ${PROJECT_SOURCE_DIR}/src
)

# PUBLIC, not PRIVATE: ome_core's own translation units and every consumer that
# includes its headers must agree on OME_ASSERTS_ENABLED. Setting this on the
# test target alone would leave order_book.cpp compiled one way and the inline
# members of Order and Quantity compiled the other -- an ODR violation, and one
# that shows up as invariants that mysteriously do not fire.
if (OME_FORCE_ASSERTS)
    target_compile_definitions(ome_core PUBLIC OME_FORCE_ASSERTS)
    message(STATUS "OME: assertions forced on (OME_ASSERT is live in every configuration).")
else ()
    message(STATUS "OME: assertions follow NDEBUG; an optimised build compiles them out.")
endif ()

target_link_libraries(ome_core
        PRIVATE
        ome::warnings
)

# Read-only book views for tests and diagnostics. Separate from ome_core so
# core can never depend on it; keep its functions out-of-line.
add_library(ome_inspection
        src/inspection/book_inspection.cpp
)

add_library(ome::inspection ALIAS ome_inspection)

target_link_libraries(ome_inspection
        PUBLIC
        ome::core
        PRIVATE
        ome::warnings
)

# ---------------------------------------------------------------------------
# No-exceptions conformance
#
# The engine never throws, catches or relies on unwinding. This compile-only
# OBJECT target proves it by building ome_core's sources with -fno-exceptions.
#
# A separate target, because whether exceptions are enabled is the consumer's
# choice, not the library's. Skipped on MSVC, where it would mean stripping
# /EHsc from the default flags.
# ---------------------------------------------------------------------------
if (CMAKE_CXX_COMPILER_ID MATCHES "^(GNU|Clang|AppleClang)$")
    add_library(ome_core_noexcept OBJECT ${OME_CORE_SOURCES})

    target_compile_features(ome_core_noexcept PRIVATE cxx_std_23)
    target_include_directories(ome_core_noexcept PRIVATE ${PROJECT_SOURCE_DIR}/src)
    target_compile_options(ome_core_noexcept PRIVATE -fno-exceptions)
    target_link_libraries(ome_core_noexcept PRIVATE ome::warnings)

    if (OME_FORCE_ASSERTS)
        target_compile_definitions(ome_core_noexcept PRIVATE OME_FORCE_ASSERTS)
    endif ()
endif ()

if (OME_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif ()

if (OME_BUILD_TESTS OR OME_BUILD_BENCHMARKS)
    add_subdirectory(bench)
endif ()
