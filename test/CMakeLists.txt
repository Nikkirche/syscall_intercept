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

# See: https://cmake.org/Wiki/CMake/Testing_With_CTest

option(EXPECT_SPURIOUS_SYSCALLS "Allow extra syscalls from instrumentation" OFF)
set(TEST_EXTRA_PRELOAD "" CACHE STRING "Additional library to preload in tests")
if(EXPECT_SPURIOUS_SYSCALLS)
	add_compile_definitions(EXPECT_SPURIOUS_SYSCALLS)
endif()

find_package(Threads REQUIRED)
include_directories(${PROJECT_SOURCE_DIR}/include ${PROJECT_SOURCE_DIR}/src)

include(CheckLanguage)
check_language(CXX)
if(CMAKE_CXX_COMPILER)
	enable_language(CXX)
	add_executable(cpp_test ../src/cpp_compile_test.cc ../src/cpp_compile_mock.c)
endif()

add_executable(asm_pattern asm_pattern.c)
target_link_libraries(asm_pattern PRIVATE syscall_intercept_base)

set(asm_patterns
	nosyscall
	pattern1
	pattern2
	pattern3
	pattern4
	pattern_loop
	pattern_loop2
	pattern_symbol_boundary0
	pattern_symbol_boundary1
	pattern_symbol_boundary2
	pattern_symbol_boundary3
	pattern_nop_padding0
	pattern_nop_padding1
	pattern_nop_padding2
	pattern_nop_padding3
	pattern_nop_padding4
	pattern_nop_padding5
	pattern_nop_padding6
	pattern_nop_padding7
	pattern_nop_padding8
	pattern_nop_padding9
	pattern_lea_rip_rdi
	pattern_lea_rip_r12
	pattern_endbr64)

set(asm_patterns_failing
	pattern_double_syscall
	pattern_rets
	pattern_jmps)

macro(add_asm_test test_name failing)
	add_library(${test_name}.in SHARED ${test_name}.in.S)
	add_library(${test_name}.out SHARED ${test_name}.out.S)
	foreach(target ${test_name}.in ${test_name}.out)
		set_target_properties(${target} PROPERTIES LINKER_LANGUAGE C)
		target_link_options(${target} PRIVATE -nostdlib)
	endforeach()
	add_test(NAME "asm_pattern_${test_name}"
		COMMAND $<TARGET_FILE:asm_pattern>
		$<TARGET_FILE:${test_name}.in>
		$<TARGET_FILE:${test_name}.out>)
	if(${failing})
		set_tests_properties("asm_pattern_${test_name}"
			PROPERTIES WILL_FAIL ON
			PASS_REGULAR_EXPRESSION "Invalid patch")
	endif()
endmacro()

foreach(name ${asm_patterns})
	add_asm_test(${name} FALSE)
endforeach()

foreach(name ${asm_patterns_failing})
	add_asm_test(${name} TRUE)
endforeach()

add_executable(fork_test fork_test.c)

add_library(hook_test_preload_o OBJECT hook_test_preload.c)

add_executable(hook_test hook_test.c)

add_library(hook_test_preload_with_shared SHARED
	$<TARGET_OBJECTS:hook_test_preload_o>)
target_link_libraries(hook_test_preload_with_shared PRIVATE syscall_intercept_shared)
add_test(NAME "hook_with_shared"
	COMMAND ${CMAKE_COMMAND}
	-DTEST_EXTRA_PRELOAD=${TEST_EXTRA_PRELOAD}
	-DLIB_FILE=$<TARGET_FILE:hook_test_preload_with_shared>
	-DTEST_PROG=$<TARGET_FILE:hook_test>
	-P ${CMAKE_CURRENT_SOURCE_DIR}/check.cmake)

# Keep static linkage coverage without installing a second library.
add_library(hook_test_static STATIC)
target_link_libraries(hook_test_static PRIVATE syscall_intercept_base)
add_library(hook_test_preload_with_static SHARED
	../src/entry.c $<TARGET_OBJECTS:hook_test_preload_o>)
target_link_libraries(hook_test_preload_with_static PRIVATE hook_test_static)
add_test(NAME "hook_with_static"
	COMMAND ${CMAKE_COMMAND}
	-DTEST_EXTRA_PRELOAD=${TEST_EXTRA_PRELOAD}
	-DLIB_FILE=$<TARGET_FILE:hook_test_preload_with_static>
	-DTEST_PROG=$<TARGET_FILE:hook_test>
	-P ${CMAKE_CURRENT_SOURCE_DIR}/check.cmake)

add_library(hook_test_clone_preload SHARED hook_test_clone_preload.c)
target_link_libraries(hook_test_clone_preload PRIVATE syscall_intercept_shared)
add_test(NAME "hook_clone"
	COMMAND ${CMAKE_COMMAND}
	-DTEST_EXTRA_PRELOAD=${TEST_EXTRA_PRELOAD}
	-DLIB_FILE=$<TARGET_FILE:hook_test_clone_preload>
	-DTEST_PROG=$<TARGET_FILE:fork_test>
	-P ${CMAKE_CURRENT_SOURCE_DIR}/check.cmake)

add_executable(test_clone_thread test_clone_thread.c)
target_link_libraries(test_clone_thread PRIVATE Threads::Threads)
add_library(test_clone_thread_preload SHARED test_clone_thread_preload.c)
target_link_libraries(test_clone_thread_preload PRIVATE syscall_intercept_shared)
add_test(NAME "clone_thread"
	COMMAND ${CMAKE_COMMAND}
	-DTEST_EXTRA_PRELOAD=${TEST_EXTRA_PRELOAD}
	-DTEST_PROG=$<TARGET_FILE:test_clone_thread>
	-DLIB_FILE=$<TARGET_FILE:test_clone_thread_preload>
	-P ${CMAKE_CURRENT_SOURCE_DIR}/check.cmake)
set_tests_properties("clone_thread"
	PROPERTIES PASS_REGULAR_EXPRESSION "clone_hook_child called")

add_library(intercept_sys_write SHARED intercept_sys_write.c)
target_link_libraries(intercept_sys_write PRIVATE syscall_intercept_shared)

add_executable(executable_with_syscall_pie executable_with_syscall.S)
target_link_options(executable_with_syscall_pie PRIVATE -pie)

add_executable(executable_with_syscall_no_pie executable_with_syscall.S)
target_link_options(executable_with_syscall_no_pie PRIVATE -no-pie)

add_test(NAME "prog_pie_intercept_libc_only"
	COMMAND ${CMAKE_COMMAND}
	-DTEST_EXTRA_PRELOAD=${TEST_EXTRA_PRELOAD}
	-DTEST_PROG=$<TARGET_FILE:executable_with_syscall_pie>
	-DLIB_FILE=$<TARGET_FILE:intercept_sys_write>
	-DTEST_PROG_ARGS=original_syscall
	-P ${CMAKE_CURRENT_SOURCE_DIR}/check.cmake)
set_tests_properties("prog_pie_intercept_libc_only"
	PROPERTIES PASS_REGULAR_EXPRESSION "original_syscall")

add_test(NAME "prog_no_pie_intercept_libc_only"
	COMMAND ${CMAKE_COMMAND}
	-DTEST_EXTRA_PRELOAD=${TEST_EXTRA_PRELOAD}
	-DTEST_PROG=$<TARGET_FILE:executable_with_syscall_no_pie>
	-DLIB_FILE=$<TARGET_FILE:intercept_sys_write>
	-DTEST_PROG_ARGS=original_syscall
	-P ${CMAKE_CURRENT_SOURCE_DIR}/check.cmake)
set_tests_properties("prog_no_pie_intercept_libc_only"
	PROPERTIES PASS_REGULAR_EXPRESSION "original_syscall")

add_test(NAME "prog_pie_intercept_all"
	COMMAND ${CMAKE_COMMAND}
	-DTEST_EXTRA_PRELOAD=${TEST_EXTRA_PRELOAD}
	-DINTERCEPT_ALL=1
	-DTEST_PROG=$<TARGET_FILE:executable_with_syscall_pie>
	-DLIB_FILE=$<TARGET_FILE:intercept_sys_write>
	-DTEST_PROG_ARGS=original_syscall
	-P ${CMAKE_CURRENT_SOURCE_DIR}/check.cmake)
set_tests_properties("prog_pie_intercept_all"
	PROPERTIES PASS_REGULAR_EXPRESSION "intercepted_call")

add_test(NAME "prog_no_pie_intercept_all"
	COMMAND ${CMAKE_COMMAND}
	-DTEST_EXTRA_PRELOAD=${TEST_EXTRA_PRELOAD}
	-DINTERCEPT_ALL=1
	-DTEST_PROG=$<TARGET_FILE:executable_with_syscall_no_pie>
	-DLIB_FILE=$<TARGET_FILE:intercept_sys_write>
	-DTEST_PROG_ARGS=original_syscall
	-P ${CMAKE_CURRENT_SOURCE_DIR}/check.cmake)
set_tests_properties("prog_no_pie_intercept_all"
	PROPERTIES PASS_REGULAR_EXPRESSION "intercepted_call")

add_executable(vfork_test vfork_test.c)
add_test(NAME "vfork_test"
	COMMAND ${CMAKE_COMMAND}
	-DTEST_EXTRA_PRELOAD=${TEST_EXTRA_PRELOAD}
	-DTEST_PROG=$<TARGET_FILE:vfork_test>
	-DLIB_FILE=$<TARGET_FILE:syscall_intercept_shared>
	-P ${CMAKE_CURRENT_SOURCE_DIR}/check.cmake)
set_tests_properties("vfork_test"
	PROPERTIES PASS_REGULAR_EXPRESSION "in_child_created_using_vfork")
