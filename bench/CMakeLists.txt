add_library(ome_bench_support STATIC
        order_flow.cpp
        outcome_check.cpp
        statistics.cpp
)

add_library(ome::bench_support ALIAS ome_bench_support)

target_include_directories(ome_bench_support PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

target_link_libraries(ome_bench_support
        PUBLIC
        ome::core
        PRIVATE
        ome::warnings
)

if (OME_BUILD_BENCHMARKS)
    add_library(ome_bench_machine STATIC
            timer.cpp
    )

    target_link_libraries(ome_bench_machine
            PUBLIC
            ome::bench_support
            PRIVATE
            ome::warnings
    )

    add_executable(timer_check timer_check.cpp)

    target_link_libraries(timer_check
            PRIVATE
            ome_bench_machine
            ome::warnings
    )
endif ()
