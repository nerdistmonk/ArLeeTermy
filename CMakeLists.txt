cmake_minimum_required(VERSION 3.9)

project(ArLeeTermy C)

if(NOT CMAKE_SYSTEM_NAME MATCHES Retro68)
	message(FATAL_ERROR "Configure with Retro68's m68k toolchain file (see README.md).")
endif()

set(WARNINGS -Wall -Wextra -Wshadow -Wduplicated-cond -Wduplicated-branches -Wlogical-op -fanalyzer)

add_application(ArLeeTermy CREATOR "ArLT" main.c console.c scrollback.c damage.c places.c fileops.c filetype.c dex.c find.c calc.c shell.c monitor.c procs.c away.c mem.c info.c help.c programs.c remote.c textfile.c call.c rolodex.c bundle.c pray.c salvage.c saveme.c clock.c sarge.c script.c line.c entropy.c ccs.c telex.c telexhead.c ping.c monocypher/monocypher.c addon/termy_line.c termy.r)

add_subdirectory(libvterm)
target_compile_options(vterm PRIVATE ${WARNINGS})

target_compile_options(ArLeeTermy PRIVATE -m68020 -m68881 -O2 -ffunction-sections ${WARNINGS})
# Built for the FPU. The linker needs the flags too, to pick the matching libraries.
set_target_properties(ArLeeTermy PROPERTIES LINK_FLAGS "-m68020 -m68881 -Wl,-gc-sections")
target_link_libraries(ArLeeTermy vterm retrocrt)
