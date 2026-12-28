include(FetchContent)

FetchContent_Declare(
        googletest
        URL https://github.com/google/googletest/archive/refs/tags/v1.15.2.zip
        URL_HASH SHA256=f179ec217f9b3b3f3c6e8b02d3e7eda997b49e4ce26d6b235c9053bec9c0bf9f
)

# Useful for Windows/MSVC.
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)

FetchContent_MakeAvailable(googletest)

# core/       value types
# book/       OrderBook and PriceLevel, without the matcher
# validation/ boundary input validation
# matching/   one file per matching behaviour
# properties/ what must hold for *every* input, not one chosen one
# build/      the build configuration the suite itself depends on
# bench/      the measurement code, whose mistakes would look like results
add_executable(ome_tests
        core/test_quantity.cpp
        core/test_price.cpp
        core/test_order.cpp
        core/test_identifier.cpp

        book/test_price_level.cpp
        book/test_order_book.cpp

        validation/test_order_validator.cpp

        matching/test_no_match.cpp
        matching/test_full_fill.cpp
        matching/test_partial_fill.cpp
        matching/test_submit_result.cpp
        matching/test_price_time_priority.cpp
        matching/test_sweep.cpp
        matching/test_cancel.cpp
        matching/test_entity_semantics.cpp
        matching/test_rejection.cpp
        matching/test_trades.cpp
        matching/test_time_in_force.cpp
        matching/test_market_order.cpp
        matching/test_replace.cpp
        matching/test_live_order_limit.cpp

        properties/test_invariants.cpp
        properties/test_differential.cpp
        properties/test_determinism.cpp

        bench/test_order_flow.cpp
        bench/test_outcome_check.cpp
        bench/test_paced_timer.cpp
        bench/test_statistics.cpp
)

# tests/support/ holds test-only helpers, included as <support/...>.
target_include_directories(ome_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

target_link_libraries(ome_tests
        PRIVATE
        ome::core
        ome::inspection
        ome::bench_support
        ome::warnings
        GTest::gtest_main
)

include(GoogleTest)
gtest_discover_tests(ome_tests)
