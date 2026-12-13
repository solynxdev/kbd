cmake_minimum_required(VERSION 3.16)

project(kbd LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(CURSES_NEED_NCURSES TRUE)
set(CURSES_NEED_WIDE TRUE)

find_package(Curses REQUIRED)
find_package(ZLIB QUIET)
find_package(Freetype QUIET)
find_package(Fontconfig QUIET)

set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS config/config.conf)
file(READ config/config.conf KBD_DEFAULT_CONFIG)
configure_file(config/defaults.hpp.in generated/defaults.hpp @ONLY)

add_executable(kbd
    src/main.cpp
    src/keyboard.cpp
    src/input.cpp
    src/menu.cpp
    src/pixels.cpp
    src/settings.cpp
    src/typing.cpp
)

target_include_directories(kbd PRIVATE
    ${CMAKE_CURRENT_BINARY_DIR}/generated
    ${CURSES_INCLUDE_DIRS}
)

target_link_libraries(kbd PRIVATE
    ${CURSES_LIBRARIES}
)

if(ZLIB_FOUND)
    target_compile_definitions(kbd PRIVATE KBD_HAVE_ZLIB)
    target_link_libraries(kbd PRIVATE ZLIB::ZLIB)
endif()

if(Freetype_FOUND AND Fontconfig_FOUND)
    target_compile_definitions(kbd PRIVATE KBD_HAVE_PIXEL_FONT)
    target_link_libraries(kbd PRIVATE Freetype::Freetype Fontconfig::Fontconfig)
endif()
