add_library(ome_bench_support STATIC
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
