cmake_minimum_required(VERSION 3.16)
project(consolecity LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CONSOLE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../console" CACHE PATH "Path to external console library")
set(IMGCAT_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../imgcat" CACHE PATH "Path to external imgcat library")

option(CONSOLECITY_TEST_MAPPING "Use palette.csv color mapping (-DTEST_MAPPING)" OFF)
option(CONSOLECITY_BUILD_TESTS "Build headless unit tests" ON)

set(CONSOLECITY_CORE_SOURCES
    src/platform/graphics_backend.cpp
    src/math/geometry.cpp
    src/render/target.cpp
    src/render/sprite.cpp
    src/world/entities.cpp
    src/world/game.cpp
    src/ui/display.cpp
)

if(EXISTS "${CONSOLE_DIR}/advancedConsole.h" AND EXISTS "${IMGCAT_DIR}/stb_image.h")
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
    )

    target_compile_options(consolecity PRIVATE -Wall -Wextra)

    if(CONSOLECITY_TEST_MAPPING)
        target_compile_definitions(consolecity PRIVATE TEST_MAPPING)
    endif()

    target_link_libraries(consolecity PRIVATE ncursesw Threads::Threads)
else()
    message(STATUS
        "External graphics dependencies not found at CONSOLE_DIR='${CONSOLE_DIR}' "
        "and IMGCAT_DIR='${IMGCAT_DIR}'. Skipping main 'consolecity' executable target; "
        "pass -DCONSOLE_DIR=... -DIMGCAT_DIR=... to build it."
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
