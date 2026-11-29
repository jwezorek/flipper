cmake_minimum_required(VERSION 3.16)

project(flipper VERSION 1.0.0 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Use Vcpkg toolchain if available
if(DEFINED ENV{VCPKG_ROOT})
    set(CMAKE_TOOLCHAIN_FILE "$ENV{VCPKG_ROOT}/scripts/buildsystems/vcpkg.cmake" CACHE STRING "")
endif()

find_package(Qt6 REQUIRED COMPONENTS Widgets Concurrent)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

set(flipper_sources
    src/analysis_panel.cpp
    src/level_solver.cpp
    src/placement.cpp
    src/edit_mode.cpp
    src/main_window.cpp
    src/hex_grid.cpp
    src/game_board.cpp
    src/flipper.cpp
)

add_executable(flipper src/main.cpp ${flipper_sources})
target_compile_definitions(flipper PRIVATE FLIPPER_DEFAULT_LEVELS="${CMAKE_CURRENT_SOURCE_DIR}/levels/test.json")

target_link_libraries(
    flipper PRIVATE 
    Qt6::Widgets Qt6::Concurrent
)

set_target_properties(flipper PROPERTIES
    WIN32_EXECUTABLE ON
    MACOSX_BUNDLE ON
)

include(CTest)
if(BUILD_TESTING)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    add_executable(level_tests tests/level_tests.cpp ${flipper_sources})
    target_include_directories(level_tests PRIVATE src)
    target_link_libraries(level_tests PRIVATE Qt6::Widgets Qt6::Concurrent Qt6::Test)
    add_test(NAME level_tests COMMAND level_tests -platform offscreen)
endif()
