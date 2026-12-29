cmake_minimum_required(VERSION 3.16)

project(sdl_example)

set(CMAKE_C_STANDARD 99)

FILE(GLOB sources src/*.c)
FILE(GLOB mcu_renderer_sources ../../src/*.c)

find_package(SDL2 CONFIG REQUIRED)

add_definitions(-D MCURENDERER_SDL)

add_executable(sdl_example ${sources} ${mcu_renderer_sources})

if(MSVC)
    # The greetings are UTF-8
    target_compile_options(sdl_example PRIVATE /utf-8)
endif()

target_include_directories(sdl_example PRIVATE ../../src ../../fonts)
target_link_libraries(sdl_example
PRIVATE
$<TARGET_NAME_IF_EXISTS:SDL2::SDL2main>
$<IF:$<TARGET_EXISTS:SDL2::SDL2>,SDL2::SDL2,SDL2::SDL2-static>
)
