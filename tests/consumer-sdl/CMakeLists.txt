# One project that finds the installed package and asks it for the SDL backend.
# It declares no dependency of its own: no FetchContent, no find_package for SDL,
# no path to a build tree. Whatever the backend needs has to arrive through the
# package file's own dependency discovery, which is the promise A2 makes about an
# installed SDL consumer - it works when its dependency packages are provided.
cmake_minimum_required(VERSION 3.25)
project(cform_consumer_sdl LANGUAGES C)

find_package(cform-ui CONFIG REQUIRED)

if(NOT CFORM_UI_HAS_SDL_BACKEND)
    message(FATAL_ERROR
        "this package carries no SDL backend. Configure the library with "
        "CFORM_WITH_SDL_BACKEND=ON and CFORM_INSTALL_SDL_BACKEND=ON, taking SDL3 "
        "and SDL3_ttf from a prefix that is in CMAKE_PREFIX_PATH here too.")
endif()

message(STATUS "found cform-ui ${cform-ui_VERSION} with the SDL backend")

add_executable(consumer_sdl main.c)
target_link_libraries(consumer_sdl PRIVATE cform::cf_backend_sdl)
