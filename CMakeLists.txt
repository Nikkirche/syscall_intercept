#
# Copyright 2017-2020, Intel Corporation
#
# Redistribution and use in source and binary forms, with or without
# modification, are permitted provided that the following conditions
# are met:
#
#     * Redistributions of source code must retain the above copyright
#       notice, this list of conditions and the following disclaimer.
#
#     * Redistributions in binary form must reproduce the above copyright
#       notice, this list of conditions and the following disclaimer in
#       the documentation and/or other materials provided with the
#       distribution.
#
#     * Neither the name of the copyright holder nor the names of its
#       contributors may be used to endorse or promote products derived
#       from this software without specific prior written permission.
#
# THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
# "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
# LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
# A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
# OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
# SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
# LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
# DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
# THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
# (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
# OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

cmake_minimum_required(VERSION 3.18)
project(syscall_intercept VERSION 0.1.0 LANGUAGES C ASM)

include(GNUInstallDirs)
option(BUILD_TESTS "Build and enable tests" ON)

find_package(zydis 4 CONFIG REQUIRED)

set(CMAKE_C_STANDARD 11)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
add_compile_definitions(_GNU_SOURCE)
add_link_options(-Wl,-z,noexecstack)

# The assembly tests patch their own fixtures and must skip the constructor.
add_library(syscall_intercept_base OBJECT
	src/disasm_wrapper.c
	src/intercept.c
	src/intercept_desc.c
	src/intercept_util.c
	src/patcher.c
	src/intercept_template.S
	src/util.S
	src/intercept_wrapper.S)
set_target_properties(syscall_intercept_base PROPERTIES C_VISIBILITY_PRESET hidden)
target_include_directories(syscall_intercept_base PUBLIC include)
target_link_libraries(syscall_intercept_base PUBLIC ${CMAKE_DL_LIBS})
target_include_directories(syscall_intercept_base PRIVATE
	"$<TARGET_PROPERTY:Zydis::Zydis,INTERFACE_INCLUDE_DIRECTORIES>")
target_compile_definitions(syscall_intercept_base PRIVATE
	ZYDIS_SONAME="$<TARGET_SONAME_FILE_NAME:Zydis::Zydis>")
list(APPEND CMAKE_BUILD_RPATH "$<TARGET_FILE_DIR:Zydis::Zydis>")

add_library(syscall_intercept_shared SHARED src/entry.c)
target_link_libraries(syscall_intercept_shared PRIVATE syscall_intercept_base)
target_link_options(syscall_intercept_shared PRIVATE
	"LINKER:--version-script=${CMAKE_CURRENT_SOURCE_DIR}/version.map")
set_target_properties(syscall_intercept_shared PROPERTIES
	LINK_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/version.map"
	OUTPUT_NAME syscall_intercept
	VERSION ${PROJECT_VERSION}
	SOVERSION ${PROJECT_VERSION_MAJOR}
	PUBLIC_HEADER include/libsyscall_intercept_hook_point.h)

install(TARGETS syscall_intercept_shared
	LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
	PUBLIC_HEADER DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
configure_file(libsyscall_intercept.pc.in libsyscall_intercept.pc @ONLY)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/libsyscall_intercept.pc
	DESTINATION ${CMAKE_INSTALL_LIBDIR}/pkgconfig)

if(BUILD_TESTS)
	enable_testing()
	add_subdirectory(test)
endif()
