# OpenClonk, http://www.openclonk.org
#
# Copyright (c) 2009-2018, The OpenClonk Team and contributors
#
# Distributed under the terms of the ISC license; see accompanying file
# "COPYING" for details.
#
# "Clonk" is a registered trademark of Matthes Bender, used with permission.
# See accompanying file "TRADEMARK" for details.
#
# To redistribute this file separately, substitute the full license texts
# for the above references.

############################################################################
# Compiler standard, LTO, and common interface target
############################################################################
include(CheckCXXCompilerFlag)

if(NOT CMAKE_CXX_STANDARD)
	set(CMAKE_CXX_STANDARD 20)
endif()
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)

# Try to enable link-time optimization / link-time code generation /
# interprocedural optimization for release builds. (It makes linking slow;
# CI turns it off on some platforms to get results faster.)
option(ENABLE_LTO "Use link-time optimization for release builds" ON)
# Android: the NDK clang rejects the IPO probe flags (e.g. -fuse-ld=gold);
# LTO also makes linking slow, so keep it off like on iOS.
if(ENABLE_LTO AND NOT OC_PLATFORM_MOBILE)
	include(CheckIPOSupported)
	check_ipo_supported(RESULT result OUTPUT output)
	if(result)
		foreach(_config MINSIZEREL RELWITHDEBINFO RELEASE)
			set(CMAKE_INTERPROCEDURAL_OPTIMIZATION_${_config} TRUE)
		endforeach()
	else()
		message(WARNING "IPO is not supported: ${output}")
	endif()
endif()

add_library(openclonk-common INTERFACE)
target_include_directories(openclonk-common INTERFACE
	${CMAKE_CURRENT_BINARY_DIR}
	${CMAKE_CURRENT_SOURCE_DIR}/src
)
# Mark thirdparty as system headers so we don't get warnings from them
target_include_directories(openclonk-common SYSTEM INTERFACE
	${CMAKE_CURRENT_SOURCE_DIR}/thirdparty
)

target_compile_definitions(openclonk-common INTERFACE
	HAVE_CONFIG_H
	$<$<CONFIG:Debug>:_DEBUG>
	$<$<NOT:$<CONFIG:Debug>>:NDEBUG>
)

if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
	target_compile_options(openclonk-common INTERFACE
		"$<$<COMPILE_LANGUAGE:CXX>:-Wall;-Wextra;-Wextra-tokens;-Wpointer-arith;-Wno-cast-align;-Wno-reorder;-Wno-unused-parameter;-Wnon-virtual-dtor;-Woverloaded-virtual>"
	)
elseif(CMAKE_COMPILER_IS_GNUCXX)
	target_compile_options(openclonk-common INTERFACE
		"$<$<COMPILE_LANGUAGE:CXX>:-Wall;-Wextra;-Wredundant-decls;-Wendif-labels;-Wpointer-arith;-Wcast-qual;-Wcast-align;-Wwrite-strings;-Winit-self;-Wsign-promo;-Wno-reorder;-Wno-unused-parameter;-Wnon-virtual-dtor;-Woverloaded-virtual;-Wformat-security>"
	)
endif()

# The simulation must compute identically on every platform. Clang (e.g. on
# arm64) and GCC may fuse a*b+c into one FMA instruction that rounds
# differently, so turn that off.
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang" OR CMAKE_COMPILER_IS_GNUCXX)
	target_compile_options(openclonk-common INTERFACE
		-ffp-contract=off
		$<$<COMPILE_LANGUAGE:CXX>:-Werror=delete-incomplete>
	)
endif()

if(APPLE)
	target_compile_options(openclonk-common INTERFACE $<$<COMPILE_LANGUAGE:CXX>:-fobjc-arc>)
	set(CMAKE_SHARED_LINKER_FLAGS "${CMAKE_SHARED_LINKER_FLAGS} -headerpad_max_install_names")
endif()

############################################################################
# Check for compiler quirks and required system headers
############################################################################
if(CMAKE_COMPILER_IS_GNUCXX AND CMAKE_CROSSCOMPILING)
	include(HandleGccCrossIncludePaths)
	HANDLE_GCC_CROSS_INCLUDE_PATHS(CXX c++)
	HANDLE_GCC_CROSS_INCLUDE_PATHS(C c)
endif()

include(CheckCXXSymbolExists)
include(CheckIncludeFileCXX)

check_cxx_symbol_exists(vasprintf stdio.h HAVE_VASPRINTF)

CHECK_INCLUDE_FILE_CXX(signal.h HAVE_SIGNAL_H)
CHECK_INCLUDE_FILE_CXX(sys/stat.h HAVE_SYS_STAT_H)
CHECK_INCLUDE_FILE_CXX(sys/types.h HAVE_SYS_TYPES_H)
CHECK_INCLUDE_FILE_CXX(unistd.h HAVE_UNISTD_H)
# Android: the NDK ships execinfo.h, but backtrace() is only available from
# API 33 up; the engine's crash handler must not reference it.
if(NOT OC_PLATFORM_ANDROID)
	CHECK_INCLUDE_FILE_CXX(execinfo.h HAVE_EXECINFO_H)
endif()
CHECK_INCLUDE_FILE_CXX(poll.h HAVE_POLL_H)
CHECK_INCLUDE_FILE_CXX(sys/inotify.h HAVE_SYS_INOTIFY_H)
CHECK_INCLUDE_FILE_CXX(sys/timerfd.h HAVE_SYS_TIMERFD_H)
CHECK_INCLUDE_FILE_CXX(sys/socket.h HAVE_SYS_SOCKET_H)
CHECK_INCLUDE_FILE_CXX(sys/eventfd.h HAVE_SYS_EVENTFD_H)
CHECK_INCLUDE_FILE_CXX(sys/file.h HAVE_SYS_FILE_H)
