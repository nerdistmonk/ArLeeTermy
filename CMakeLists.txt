cmake_minimum_required(VERSION 3.9)

project(ArLeeTermy C)

if(NOT CMAKE_SYSTEM_NAME MATCHES Retro68)
	message(FATAL_ERROR "Configure with Retro68's m68k toolchain file (see README.md).")
endif()

add_application(ArLeeTermy CREATOR "ArLT" main.c console.c damage.c places.c fileops.c dex.c calc.c shell.c programs.c addon/termy_line.c termy.r)

add_subdirectory(libvterm)

set(WARNINGS -Wall -Wextra -Wshadow -Wduplicated-cond -Wduplicated-branches -Wlogical-op -fanalyzer)
target_compile_options(ArLeeTermy PRIVATE -m68020 -msoft-float -O2 -ffunction-sections ${WARNINGS})
set_target_properties(ArLeeTermy PROPERTIES LINK_FLAGS "-Wl,-gc-sections")
target_link_libraries(ArLeeTermy vterm retrocrt)
