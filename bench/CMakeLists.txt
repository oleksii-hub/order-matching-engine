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
            platform.cpp
            timer.cpp
    )

    if (WIN32)
        target_compile_definitions(ome_bench_machine PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
    endif ()

    target_link_libraries(ome_bench_machine
            PUBLIC
            ome::bench_support
            PRIVATE
            ome::warnings
    )

    foreach (program IN ITEMS timer_check latency_benchmark)
        add_executable(${program} ${program}.cpp)
        target_link_libraries(${program}
                PRIVATE
                ome_bench_machine
                ome::warnings
        )
    endforeach ()

    target_link_libraries(latency_benchmark PRIVATE ome::inspection)
endif ()
