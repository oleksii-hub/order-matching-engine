include(FetchContent)

FetchContent_Declare(
        googletest
        URL https://github.com/google/googletest/archive/refs/tags/v1.15.2.zip
)

# Useful for Windows/MSVC.
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)

FetchContent_MakeAvailable(googletest)

# Test layout mirrors src/: tests/<component>/test_<subject>.cpp
add_executable(ome_tests
        core/test_quantity.cpp
        core/test_price.cpp
        core/test_order.cpp
        core/test_identifier.cpp
        book/test_price_level.cpp
        book/test_order_book.cpp
        validation/test_order_validator.cpp
        matching/test_matching_rejection.cpp
        matching/test_matching_no_match.cpp
        matching/test_matching_full_fill.cpp
        matching/test_matching_partial_fill.cpp
        matching/test_matching_price_time_priority.cpp
        matching/test_matching_sequential.cpp
        matching/test_matching_cancel.cpp
        matching/test_trade_events.cpp
        matching/test_invariants.cpp
        boundary/test_order_request_contract.cpp
)

# tests/support/ holds test-only helpers, included as <support/...>.
target_include_directories(ome_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

target_link_libraries(ome_tests
        PRIVATE
        ome::core
        ome::warnings
        GTest::gtest_main
)

include(GoogleTest)
gtest_discover_tests(ome_tests)
