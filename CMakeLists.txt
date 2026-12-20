cmake_minimum_required(VERSION 3.16)
project(shardcache CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
add_compile_options(-Wall -Wextra -Wpedantic)
find_package(Threads REQUIRED)

add_library(shardcache INTERFACE)
target_include_directories(shardcache INTERFACE include)

add_executable(shardcache_demo src/main.cpp)
target_link_libraries(shardcache_demo PRIVATE shardcache)

enable_testing()
add_executable(cache_test tests/cache_test.cpp)
target_link_libraries(cache_test PRIVATE shardcache Threads::Threads)
add_test(NAME cache_test COMMAND cache_test)

add_executable(cluster_test tests/cluster_test.cpp)
target_link_libraries(cluster_test PRIVATE shardcache Threads::Threads)
add_test(NAME cluster_test COMMAND cluster_test)

add_executable(shardcache_bench bench/bench.cpp)
target_link_libraries(shardcache_bench PRIVATE shardcache Threads::Threads)
