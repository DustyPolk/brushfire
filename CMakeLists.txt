cmake_minimum_required(VERSION 3.25)
project(brushfire VERSION 0.1.0 LANGUAGES CXX C)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Release or Debug" FORCE)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(BRUSHFIRE_SANITIZE "Build with the address and undefined behavior sanitizers" OFF)
if(BRUSHFIRE_SANITIZE)
  add_compile_options(-fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer -g)
  # What is never set is filled with junk, so that a test fails instead of being lucky. The library checks each index.
  add_compile_options(-ftrivial-auto-var-init=pattern -D_GLIBCXX_ASSERTIONS)
  add_link_options(-fsanitize=address,undefined)
  add_compile_definitions(BRUSHFIRE_SANITIZE)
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
# Every loop begins at a line of the processor's memory, or a change in one of them could make another one slower.
target_compile_options(paint PUBLIC -ffp-contract=off PRIVATE -O3 -march=x86-64-v3 -falign-loops=64)
target_link_libraries(paint PUBLIC ours)

find_package(PkgConfig REQUIRED)
pkg_check_modules(ZSTD REQUIRED IMPORTED_TARGET libzstd)
pkg_check_modules(PNG REQUIRED IMPORTED_TARGET libpng)
pkg_check_modules(WEBP REQUIRED IMPORTED_TARGET libwebp libwebpdemux)
pkg_check_modules(ZLIB REQUIRED IMPORTED_TARGET zlib)

file(GLOB FILES_SOURCES CONFIGURE_DEPENDS src/files/*.cpp)
add_library(files STATIC ${FILES_SOURCES})
target_include_directories(files SYSTEM PRIVATE third_party/stb third_party/qoi)
target_link_libraries(files PUBLIC paint PRIVATE PkgConfig::ZSTD PkgConfig::PNG PkgConfig::WEBP PkgConfig::ZLIB)
set_source_files_properties(src/files/stb.cpp PROPERTIES COMPILE_OPTIONS "-w")

# Pictures of the panels.
file(GLOB LOOK_SOURCES CONFIGURE_DEPENDS src/look/*.cpp)
add_library(look STATIC ${LOOK_SOURCES})
target_link_libraries(look PUBLIC ours PRIVATE plutovg)

# What the app is doing, and its panels.
add_library(app STATIC src/app/app.cpp src/app/hand.cpp src/app/faces.cpp src/app/features.cpp src/app/library.cpp src/app/library_panel.cpp
            src/app/line.cpp src/app/links.cpp src/app/pad.cpp src/app/panels.cpp src/app/places.cpp src/app/previews.cpp src/app/report.cpp
            src/app/studio.cpp src/app/studio_face.cpp src/app/values.cpp)
target_link_libraries(app PUBLIC paint look)

# What is around it: the window, the hand and the keys. Only this knows SDL.
find_package(SDL3 3.4 REQUIRED CONFIG)
add_library(shell STATIC src/app/input.cpp src/app/mesh.cpp src/app/view.cpp src/app/picker.cpp src/app/brush_files.cpp src/app/importer.cpp
            src/app/keeper.cpp src/app/desk.cpp)
target_link_libraries(shell PUBLIC app files SDL3::SDL3)
target_compile_definitions(shell PRIVATE BRUSHFIRE_VERSION="${PROJECT_VERSION}")

add_executable(brushfire src/app/main.cpp)
target_link_libraries(brushfire PRIVATE shell)

include(GNUInstallDirs)
install(TARGETS brushfire)
install(FILES packaging/brushfire.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES packaging/brushfire.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)

# The app without a screen and without a hand, see scripts/.
add_executable(drive src/drive/main.cpp)
target_link_libraries(drive PRIVATE shell)

# How long the engine takes for stamps and tiles.
add_executable(bench src/bench/main.cpp)
target_link_libraries(bench PRIVATE paint)

enable_testing()
add_test(NAME borders COMMAND ${CMAKE_SOURCE_DIR}/tests/borders.sh ${CMAKE_SOURCE_DIR}/src)

# The tests of one module: one program, which links only what the module may use, and one entry for each of its files,
# so that they can run at the same time.
function(module_tests module)
  file(GLOB files CONFIGURE_DEPENDS tests/${module}/*.cpp)
  if(NOT files)
    return()
  endif()
  add_executable(${module}_tests tests/main.cpp ${files})
  target_include_directories(${module}_tests SYSTEM PRIVATE third_party/doctest)
  target_include_directories(${module}_tests PRIVATE tests tests/${module})
  target_link_libraries(${module}_tests PRIVATE ${ARGN})
  foreach(file ${files})
    get_filename_component(name ${file} NAME_WE)
    add_test(NAME ${module}/${name} COMMAND ${module}_tests "--source-file=*/${module}/${name}.cpp" --no-intro)
  endforeach()
endfunction()

module_tests(paint paint)
module_tests(files files)
module_tests(look look plutovg)
module_tests(app app)
module_tests(shell shell)

# Tools for checking the app, also beside the old one. The app itself does not need them.
foreach(tool repack pixels fuzz)
  add_executable(${tool} tools/${tool}.cpp)
  target_link_libraries(${tool} PRIVATE files)
endforeach()
