# Host tests for mcu-renderer
#
#   cmake -S tests -B build/tests
#   cmake --build build/tests
#   ctest --test-dir build/tests --output-on-failure

cmake_minimum_required(VERSION 3.16)

project(mcu_renderer_tests C)

set(CMAKE_C_STANDARD 99)

enable_testing()

add_executable(textbuffer-test
    textbuffer-test.c
    ../src/mcu-renderer.c
    ../src/mcu-renderer-st7789.c
)

target_include_directories(textbuffer-test PRIVATE
    .
    ../src
    ../src/mcu-renderer-fonts
)

add_test(NAME textbuffer-test COMMAND textbuffer-test)

add_executable(st7565-test
    st7565-test.c
    ../src/mcu-renderer.c
    ../src/mcu-renderer-st7565.c
)

target_include_directories(st7565-test PRIVATE
    ../src
    ../src/mcu-renderer-fonts
)

add_test(NAME st7565-test COMMAND st7565-test)

# Only built when SDL2 is found
find_package(SDL2 CONFIG QUIET)

if(SDL2_FOUND)
    add_executable(sdl-test
        sdl-test.c
        ../src/mcu-renderer.c
    )

    target_compile_definitions(sdl-test PRIVATE MCURENDERER_SDL)

    target_include_directories(sdl-test PRIVATE
        ../src
        ../src/mcu-renderer-fonts
    )

    target_link_libraries(sdl-test PRIVATE
        $<IF:$<TARGET_EXISTS:SDL2::SDL2>,SDL2::SDL2,SDL2::SDL2-static>
    )

    add_test(NAME sdl-test COMMAND sdl-test)
endif()
