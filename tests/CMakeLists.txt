include(FetchContent)

FetchContent_Declare(
        googletest
        URL https://github.com/google/googletest/archive/refs/tags/v1.15.2.zip
)

# Useful for Windows/MSVC.
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)

FetchContent_MakeAvailable(googletest)

add_executable(ome_tests
        quantity/quantity_tests.cpp
        order/test_order_validation.cpp
        order/test_order_book.cpp
        matching/test_matching_no_match.cpp
        matching/test_matching_full_fill.cpp
        matching/test_matching_partial_fill.cpp
        matching/test_matching_price_time_priority.cpp
        matching/test_matching_sequential.cpp
        matching/test_trade_events.cpp
)

target_link_libraries(ome_tests
        PRIVATE
        ome::core
        GTest::gtest_main
)

include(GoogleTest)
gtest_discover_tests(ome_tests)
