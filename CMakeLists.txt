cmake_minimum_required(VERSION 3.16)
project(consolecity LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/external/console/advancedConsole.h")
    set(DEFAULT_CONSOLE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/external/console")
else()
    set(DEFAULT_CONSOLE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../console")
endif()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/external/imgcat/colorMap.h")
    set(DEFAULT_IMGCAT_DIR "${CMAKE_CURRENT_SOURCE_DIR}/external/imgcat")
else()
    set(DEFAULT_IMGCAT_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../imgcat")
endif()

set(CONSOLE_DIR "${DEFAULT_CONSOLE_DIR}" CACHE PATH "Path to console library")
set(IMGCAT_DIR "${DEFAULT_IMGCAT_DIR}" CACHE PATH "Path to imgcat library")

option(CONSOLECITY_TEST_MAPPING "Use palette.csv color mapping (-DTEST_MAPPING)" OFF)
option(CONSOLECITY_BUILD_TESTS "Build headless unit tests" ON)

set(CONSOLECITY_CORE_SOURCES
    src/platform/graphics_backend.cpp
    src/math/geometry.cpp
    src/render/camera.cpp
    src/render/target.cpp
    src/render/sprite.cpp
    src/sim/sim_clock.cpp
    src/sim/economy.cpp
    src/sim/simulation.cpp
    src/sim/zone_growth.cpp
    src/world/entities.cpp
    src/world/game.cpp
    src/world/zoning.cpp
    src/world/save_load.cpp
    src/ui/ui_state.cpp
    src/ui/display.cpp
)

set(HAS_STB_IMAGE FALSE)
if(EXISTS "${IMGCAT_DIR}/stb_image.h" OR EXISTS "${IMGCAT_DIR}/third_party/stb_image.h")
    set(HAS_STB_IMAGE TRUE)
endif()

if(EXISTS "${CONSOLE_DIR}/advancedConsole.h" AND HAS_STB_IMAGE)
    find_package(Threads REQUIRED)

    add_executable(consolecity
        ${CONSOLECITY_CORE_SOURCES}
        src/main.cpp
        "${CONSOLE_DIR}/advancedConsole.cpp"
        "${CONSOLE_DIR}/console.linux.cpp"
    )

    target_include_directories(consolecity PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
    )
    target_include_directories(consolecity SYSTEM PRIVATE
        "${CONSOLE_DIR}"
        "${IMGCAT_DIR}"
        "${IMGCAT_DIR}/third_party"
    )

    target_compile_options(consolecity PRIVATE -Wall -Wextra)

    if(CONSOLECITY_TEST_MAPPING)
        target_compile_definitions(consolecity PRIVATE TEST_MAPPING)
    endif()

    target_link_libraries(consolecity PRIVATE ncursesw Threads::Threads)
else()
    message(STATUS
        "Console/imgcat dependencies not found at CONSOLE_DIR='${CONSOLE_DIR}' "
        "and IMGCAT_DIR='${IMGCAT_DIR}'. Run 'git submodule update --init' or "
        "pass -DCONSOLE_DIR=... -DIMGCAT_DIR=... to build 'consolecity'."
    )
endif()

if(CONSOLECITY_BUILD_TESTS)
    enable_testing()

    add_executable(consolecity_tests
        ${CONSOLECITY_CORE_SOURCES}
        tests/unit_tests.cpp
    )

    target_include_directories(consolecity_tests PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/mocks"
    )

    target_compile_definitions(consolecity_tests PRIVATE CONSOLECITY_HEADLESS_TEST)
    target_compile_options(consolecity_tests PRIVATE -Wall -Wextra)

    add_test(NAME consolecity_tests COMMAND consolecity_tests)
endif()
