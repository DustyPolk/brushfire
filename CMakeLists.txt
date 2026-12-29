cmake_minimum_required(VERSION 3.25)
project(bloodraw VERSION 0.1.0 LANGUAGES CXX C)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Release or Debug" FORCE)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(BLOODRAW_SANITIZE "Build with the address and undefined behavior sanitizers" OFF)
if(BLOODRAW_SANITIZE)
  add_compile_options(-fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer -g)
  add_link_options(-fsanitize=address,undefined)
endif()

# Copies of other people's code, see third_party/VERSIONS.md.
file(GLOB PLUTOVG_SOURCES CONFIGURE_DEPENDS third_party/plutovg/source/*.c)
add_library(plutovg STATIC ${PLUTOVG_SOURCES})
target_include_directories(plutovg SYSTEM PUBLIC third_party/plutovg/include)
target_include_directories(plutovg PRIVATE third_party/plutovg/source)
target_compile_definitions(plutovg PRIVATE PLUTOVG_BUILD PUBLIC PLUTOVG_BUILD_STATIC)
target_compile_options(plutovg PRIVATE -w)
target_link_libraries(plutovg PRIVATE m)

add_library(ours INTERFACE)
target_include_directories(ours INTERFACE src)
target_compile_options(ours INTERFACE -Wall -Wextra -Wpedantic -Wshadow)

# The engine depends on nothing. Its pixels must come out the same everywhere, so multiply and add are never fused.
file(GLOB PAINT_SOURCES CONFIGURE_DEPENDS src/paint/*.cpp)
add_library(paint STATIC ${PAINT_SOURCES})
target_compile_options(paint PUBLIC -ffp-contract=off PRIVATE -O3 -march=x86-64-v3)
target_link_libraries(paint PUBLIC ours)

enable_testing()
file(GLOB PAINT_TESTS CONFIGURE_DEPENDS tests/paint/*.cpp)
add_executable(paint_tests tests/main.cpp ${PAINT_TESTS})
target_include_directories(paint_tests SYSTEM PRIVATE third_party/doctest)
target_include_directories(paint_tests PRIVATE tests tests/paint)
target_link_libraries(paint_tests PRIVATE paint)
add_test(NAME paint COMMAND paint_tests)
add_test(NAME borders COMMAND ${CMAKE_SOURCE_DIR}/tests/borders.sh ${CMAKE_SOURCE_DIR}/src)
