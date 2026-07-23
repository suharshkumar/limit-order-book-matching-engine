cmake_minimum_required(VERSION 3.14)
project(limit_order_book CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

add_compile_options(-Wall -Wextra)

# --- Core library -----------------------------------------------------------
add_library(orderbook src/OrderBook.cpp)
target_include_directories(orderbook PUBLIC include)

# --- Demo executable --------------------------------------------------------
add_executable(demo src/main.cpp)
target_link_libraries(demo PRIVATE orderbook)

# --- Benchmark harness ------------------------------------------------------
add_executable(benchmark bench/benchmark.cpp)
target_link_libraries(benchmark PRIVATE orderbook)
target_compile_options(benchmark PRIVATE -O3)

# --- Avellaneda-Stoikov market-making simulation ----------------------------
add_executable(market_maker src/market_maker_sim.cpp)
target_link_libraries(market_maker PRIVATE orderbook)
target_compile_options(market_maker PRIVATE -O3)

# --- Tests (GoogleTest, fetched automatically) ------------------------------
include(FetchContent)
FetchContent_Declare(
  googletest
  URL https://github.com/google/googletest/archive/refs/tags/v1.14.0.zip
)
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

enable_testing()
add_executable(orderbook_tests tests/test_orderbook.cpp tests/test_market_maker.cpp)
target_link_libraries(orderbook_tests PRIVATE orderbook GTest::gtest_main)

include(GoogleTest)
gtest_discover_tests(orderbook_tests)
