cmake_minimum_required(VERSION 3.9)

project(ccs C)

set(CMAKE_C_STANDARD 11)
if(NOT CMAKE_BUILD_TYPE)
	set(CMAKE_BUILD_TYPE Release)
endif()

# the security, rolodex and file header code is the Mac's own
add_executable(ccs main.c edit.c phone.c files.c ping.c
	../call.c ../rolodex.c ../telexhead.c ../monocypher/monocypher.c)
target_include_directories(ccs PRIVATE ..)
target_compile_definitions(ccs PRIVATE _GNU_SOURCE)
target_compile_options(ccs PRIVATE
	-Wall -Wextra -Wshadow -Wduplicated-cond -Wduplicated-branches -Wlogical-op -fanalyzer)

install(TARGETS ccs DESTINATION bin)
