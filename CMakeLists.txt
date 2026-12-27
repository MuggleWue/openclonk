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

# 3.16 is the minimum; policies introduced up to 3.31 use their new behavior.
cmake_minimum_required(VERSION 3.16...3.31)

# Don't allow people to build "Release" builds because there's no reason to do that.
# Use one of RelWithDebInfo or MinSizeRel instead.
set(CMAKE_CONFIGURATION_TYPES Debug RelWithDebInfo MinSizeRel CACHE STRING "List of supported configuration types." FORCE)

# Set a default build type as the empty build type is without either debug
# symbols or optimizations and thus completely useless.
if(NOT CMAKE_BUILD_TYPE)
	set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()

project(openclonk CXX C)

option(USE_CCACHE "Use ccache or sccache if available to speed up rebuilds (Ninja/Makefiles)" ON)
if(USE_CCACHE AND NOT CMAKE_C_COMPILER_LAUNCHER AND NOT CMAKE_CXX_COMPILER_LAUNCHER
		AND CMAKE_GENERATOR MATCHES "Ninja|Makefiles")
	find_program(OC_CCACHE_PROGRAM NAMES ccache sccache)
	if(OC_CCACHE_PROGRAM)
		message(STATUS "Using compiler cache: ${OC_CCACHE_PROGRAM}")
		set(CMAKE_C_COMPILER_LAUNCHER "${OC_CCACHE_PROGRAM}")
		set(CMAKE_CXX_COMPILER_LAUNCHER "${OC_CCACHE_PROGRAM}")
	endif()
endif()
if((CMAKE_C_COMPILER_LAUNCHER OR CMAKE_CXX_COMPILER_LAUNCHER)
		AND (CMAKE_CXX_COMPILER_ID STREQUAL "GNU" OR CMAKE_CXX_COMPILER_ID MATCHES "Clang"))
	# Keep debug paths worktree-independent when sharing a compiler cache across checkouts.
	add_compile_options("-ffile-prefix-map=${CMAKE_SOURCE_DIR}=.")
endif()
if(CMAKE_SYSTEM_NAME STREQUAL "Android")
	set(OC_PLATFORM_ANDROID ON)
	# The Android client is a shared library loaded by SDLActivity (see
	# android/); host tools come from a native build via IMPORT_NATIVE_TOOLS.
	if(HEADLESS_ONLY OR C4GROUP_TOOL_ONLY)
		message(FATAL_ERROR "The Android client needs a separate native tools build.")
	endif()
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
	set(OC_PLATFORM_IOS ON)
	# The iPhone and iPad app (see ios/ and docs/ios/README.md); host tools
	# come from a native build via IMPORT_NATIVE_TOOLS.
	if(HEADLESS_ONLY OR C4GROUP_TOOL_ONLY)
		message(FATAL_ERROR "The iOS client needs a separate native tools build.")
	endif()
endif()
option(OC_PLATFORM_SAILFISH "Build the client for SailfishOS (see docs/sailfishos/README.md). Can also be tested on a Linux computer." OFF)
# Apps for phones and tablets: no command line tools or tests
if(OC_PLATFORM_ANDROID OR OC_PLATFORM_IOS OR OC_PLATFORM_SAILFISH)
	set(OC_PLATFORM_MOBILE ON)
endif()

# Functions that need the internet. The app for iPhone and iPad does without them for now: Apple asks for
# reporting, blocking and deleting accounts first (see "Only Wi-Fi games" in docs/ios/README.md).
if(OC_PLATFORM_IOS)
	set(OC_INTERNET_DEFAULT OFF)
else()
	set(OC_INTERNET_DEFAULT ON)
endif()
option(OC_INTERNET_GAMES "Find and offer games on the internet. Without it, only games in the local network." ${OC_INTERNET_DEFAULT})
option(OC_ONLINE_SERVICES "League, public chat (IRC) and download of mods." ${OC_INTERNET_DEFAULT})

# There is no game for computers. Linux and macOS are only needed to build and
# test the apps: c4group packs the game data, the headless server runs the tests
# and, on Linux, the client can be started for a look at the menus and the game.
if(NOT OC_PLATFORM_MOBILE)
	if(NOT CMAKE_SYSTEM_NAME MATCHES "^(Linux|Darwin)$")
		message(FATAL_ERROR "OpenClonk is an app for Android, iPhone, iPad and SailfishOS. Its tools and tests need Linux or macOS.")
	elseif(APPLE AND NOT HEADLESS_ONLY AND NOT C4GROUP_TOOL_ONLY)
		message(FATAL_ERROR "There is no app for macOS. Use tools/ios/build.sh for iPhone and iPad, or HEADLESS_ONLY for the server and the tests.")
	endif()
endif()

set(CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")

include(Version)

############################################################################
# User selectable options
############################################################################
option(PROJECT_FOLDERS "Put source files into subfolders in project file" ON)
option(HEADLESS_ONLY "Only build the tools, the server and the tests, not the client (still needs libpng)." OFF)
option(C4GROUP_TOOL_ONLY "Only build c4group binary." OFF)

set_property(GLOBAL PROPERTY USE_FOLDERS ${PROJECT_FOLDERS})

############################################################################
# Compiler flags, dependencies, and source lists
############################################################################
include(CompilerFlags)
include(Dependencies)
include(SourceLists)

############################################################################
# Core static libraries
############################################################################
add_library(libmisc STATIC
	src/C4Include.cpp
	src/c4group/C4Group.cpp
	src/c4group/C4Group.h
	src/c4group/C4PackCache.cpp
	src/c4group/C4PackCache.h
	src/c4group/C4Update.cpp
	src/c4group/C4Update.h
	src/c4group/C4ZipArchive.cpp
	src/c4group/C4ZipArchive.h
	src/c4group/C4GzFile.cpp
	src/c4group/C4GzFile.h
	src/c4group/CStdFile.cpp
	src/c4group/CStdFile.h
	src/graphics/C4BltTransform.cpp
	src/graphics/C4BltTransform.h
	src/lib/C4InputValidation.cpp
	src/lib/C4InputValidation.h
	src/lib/C4Markup.cpp
	src/lib/C4Markup.h
	src/lib/C4Random.cpp
	src/lib/C4Random.h
	src/lib/C4SimpleLog.cpp
	src/lib/C4WordFilter.cpp
	src/lib/C4WordFilter.h
	src/lib/SHA1.h
	src/lib/Standard.cpp
	src/lib/Standard.h
	src/lib/StdBuf.cpp
	src/lib/StdBuf.h
	src/lib/StdCompiler.cpp
	src/lib/StdString.cpp
	src/lib/StdString.h
	src/lib/StdCompiler.h
	src/lib/StdResStr2.cpp
	src/network/C4NetIO.cpp
	src/network/C4NetIO.h
	src/network/C4Network2Address.cpp
	src/network/C4Network2Address.h
	src/network/C4PuncherPacket.cpp
	src/network/C4PuncherPacket.h
	src/platform/StdFile.cpp
	src/platform/StdFile.h
	src/platform/StdScheduler.cpp
	src/platform/StdSchedulerPoll.cpp
	src/platform/StdScheduler.h
	src/platform/C4TimeMilliseconds.cpp
	src/platform/C4TimeMilliseconds.h
	${OC_LICENSES}

	# pcg is a header-only library listed solely so IDE generators show it.
	thirdparty/pcg/pcg_extras.hpp
	thirdparty/pcg/pcg_random.hpp
	thirdparty/pcg/pcg_uint128.hpp
)

target_link_libraries(libmisc PUBLIC openclonk-common)
if(TARGET Threads::Threads)
	target_link_libraries(libmisc PUBLIC Threads::Threads)
endif()
if(UNIX AND NOT APPLE AND NOT OC_PLATFORM_ANDROID)
	target_link_libraries(libmisc PUBLIC rt)
endif()

add_library(libc4script STATIC
	src/C4Include.cpp
	src/c4group/C4ComponentHost.cpp
	src/c4group/C4ComponentHost.h
	src/c4group/C4GroupSet.cpp
	src/c4group/C4GroupSet.h
	src/c4group/C4LangStringTable.cpp
	src/c4group/C4LangStringTable.h
	src/lib/C4RandomRecord.cpp
	src/lib/C4Real.cpp
	src/lib/C4Real.h
	src/script/C4Aul.cpp
	src/script/C4Aul.h
	src/script/C4AulAST.h
	src/script/C4AulCompiler.cpp
	src/script/C4AulCompiler.h
	src/script/C4AulDefFunc.h
	src/script/C4AulExec.cpp
	src/script/C4AulExec.h
	src/script/C4AulFunc.cpp
	src/script/C4AulFunc.h
	src/script/C4AulLink.cpp
	src/script/C4AulParse.cpp
	src/script/C4AulParse.h
	src/script/C4AulScriptFunc.cpp
	src/script/C4AulScriptFunc.h
	src/script/C4AulWarnings.h
	src/script/C4Effect.cpp
	src/script/C4Effect.h
	src/script/C4PropList.cpp
	src/script/C4PropList.h
	src/script/C4Script.cpp
	src/script/C4ScriptHost.cpp
	src/script/C4ScriptHost.h
	src/script/C4ScriptLibraries.cpp
	src/script/C4ScriptLibraries.h
	src/script/C4StringTable.cpp
	src/script/C4StringTable.h
	src/script/C4Value.cpp
	src/script/C4Value.h
	src/script/C4ValueArray.cpp
	src/script/C4ValueArray.h
	src/script/C4ValueMap.cpp
	src/script/C4ValueMap.h
)
add_subdirectory(thirdparty/blake2)
set_property(TARGET blake2 PROPERTY FOLDER "Third-party libraries")
target_link_libraries(libc4script PUBLIC blake2 libmisc)
# Make sure the bundled blake2.h wins over a system-wide one (e.g. Homebrew libb2 in /opt/homebrew/include)
target_include_directories(libc4script BEFORE PRIVATE $<TARGET_PROPERTY:blake2,INTERFACE_INCLUDE_DIRECTORIES>)

if(NOT C4GROUP_TOOL_ONLY)
	add_library(libopenclonk STATIC
		${OC_LIBOPENCLONK_SOURCES}
	)

	target_link_libraries(libopenclonk PUBLIC
		openclonk-common
		libc4script
		libmisc
		tinyxml2::tinyxml2
		$<$<TARGET_EXISTS:CURL::libcurl>:CURL::libcurl>
		$<$<TARGET_EXISTS:SDL3::Headers>:SDL3::Headers>
	)
	if(TARGET PNG::PNG)
		target_link_libraries(libopenclonk PUBLIC PNG::PNG)
	elseif(PNG_LIBRARIES)
		target_link_libraries(libopenclonk PUBLIC ${PNG_LIBRARIES})
	endif()
	target_compile_definitions(libopenclonk PRIVATE "COMPILED_AS_C4LIBRARY")
	# libopenclonk, libc4script, and libmisc have mutual symbol references
	# (e.g. libmisc/C4Random -> libc4script/C4RandomRecord, libc4script -> libopenclonk/C4AulDebug).
	# Keep libopenclonk first so C4Log beats libmisc's C4SimpleLog, and rescan the group on single-pass linkers.
	if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.24 AND
	   (CMAKE_CXX_LINK_GROUP_USING_RESCAN_SUPPORTED OR CMAKE_LINK_GROUP_USING_RESCAN_SUPPORTED))
		set(OC_ENGINE_LIBS "$<LINK_GROUP:RESCAN,libopenclonk,libc4script,libmisc>")
	elseif(UNIX AND NOT APPLE)
		set(OC_ENGINE_LIBS libopenclonk libmisc libc4script libopenclonk libmisc)
	else()
		set(OC_ENGINE_LIBS libopenclonk libc4script libmisc)
	endif()
endif()

target_compile_definitions(libmisc PRIVATE "COMPILED_AS_C4LIBRARY")
target_compile_definitions(libc4script PRIVATE "COMPILED_AS_C4LIBRARY")

############################################################################
# Executables
############################################################################
# Name of the graphical client target; overridden for platforms that load
# the engine differently (Android: shared library "main").
set(OC_CLIENT_TARGET openclonk)

if(NOT OC_PLATFORM_MOBILE)
	add_executable(c4script
		include/c4script/c4script.h
		src/script/C4ScriptMain.cpp
		src/script/C4ScriptStandalone.cpp
		src/script/C4ScriptStandaloneStubs.cpp
	)
	set_property(TARGET c4script PROPERTY FOLDER "Utilities")
	target_compile_definitions(c4script PRIVATE "USE_CONSOLE")
	target_link_libraries(c4script PRIVATE
		libmisc
		libc4script
	)
endif()

if(NOT HEADLESS_ONLY AND NOT C4GROUP_TOOL_ONLY)
	if(OC_PLATFORM_ANDROID)
		# Android apps load the engine as a shared library from SDLActivity;
		# SDL3 invokes the exported SDL_main entry point inside it.
		add_library(main SHARED
			${OC_SYSTEM_SOURCES}
			${OC_GUI_SOURCES}
			${OC_CLONK_SOURCES}
		)
		set(OC_CLIENT_TARGET main)
	else()
		add_executable(openclonk MACOSX_BUNDLE
			${OC_SYSTEM_SOURCES}
			${OC_GUI_SOURCES}
			${OC_CLONK_SOURCES}
		)
		set(OC_CLIENT_TARGET openclonk)
	endif()

	target_link_libraries(${OC_CLIENT_TARGET} PRIVATE
		$<$<TARGET_EXISTS:Freetype::Freetype>:Freetype::Freetype>
		${HARFBUZZ_LIBRARIES}
		$<$<TARGET_EXISTS:PNG::PNG>:PNG::PNG>
		$<$<TARGET_EXISTS:JPEG::JPEG>:JPEG::JPEG>
		$<$<TARGET_EXISTS:CURL::libcurl>:CURL::libcurl>
		$<$<TARGET_EXISTS:OpenClonk::Audio>:OpenClonk::Audio>
		${EXECINFO_LIBRARY}
		${OPENGL_LIBRARIES}
		${OC_ENGINE_LIBS}
	)
	target_include_directories(${OC_CLIENT_TARGET} SYSTEM PRIVATE ${HARFBUZZ_INCLUDE_DIRS})
	target_link_libraries(${OC_CLIENT_TARGET} PRIVATE SDL3::SDL3)
	if(OC_PLATFORM_ANDROID)
		# GLES3 rendering path (cf. src/graphics/C4GL.h); Epoxy is a
		# desktop GL loader and not available on Android.
		target_link_libraries(${OC_CLIENT_TARGET} PRIVATE GLESv3 EGL log android)
	elseif(OC_PLATFORM_IOS)
		target_link_libraries(${OC_CLIENT_TARGET} PRIVATE "-framework OpenGLES")
	else()
		target_link_libraries(${OC_CLIENT_TARGET} PRIVATE Epoxy::Epoxy)
	endif()
	if(OC_PLATFORM_SAILFISH)
		include(Sailfish)
		oc_configure_sailfish_client(${OC_CLIENT_TARGET})
	endif()
	if(OC_PLATFORM_IOS)
		# For C4AppIOS.mm and C4ImagePickerIOS.mm
		target_link_libraries(${OC_CLIENT_TARGET} PRIVATE
			"-framework UIKit -framework Foundation -framework AVFAudio -framework PhotosUI -framework UniformTypeIdentifiers")
	endif()

	if(HAVE_BACKWARD)
		target_link_libraries(${OC_CLIENT_TARGET} PRIVATE Backward::Backward)
	endif()
endif()

if(NOT C4GROUP_TOOL_ONLY AND NOT OC_PLATFORM_MOBILE)
	add_executable(openclonk-server
		${OC_SYSTEM_SOURCES}
		${OC_CLONK_SOURCES}
		src/platform/C4AppT.cpp
		src/platform/C4StdInProc.cpp
		src/platform/C4StdInProc.h
	)
	target_compile_definitions(openclonk-server PRIVATE "USE_CONSOLE")

	target_link_libraries(openclonk-server PRIVATE
		$<$<TARGET_EXISTS:PNG::PNG>:PNG::PNG>
		$<$<TARGET_EXISTS:JPEG::JPEG>:JPEG::JPEG>
		$<$<TARGET_EXISTS:CURL::libcurl>:CURL::libcurl>
		$<$<TARGET_EXISTS:SDL3::Headers>:SDL3::Headers>
		$<$<TARGET_EXISTS:Readline::Readline>:Readline::Readline>
		${EXECINFO_LIBRARY}
		${OC_ENGINE_LIBS}
	)
	if(APPLE)
		target_link_libraries(openclonk-server PRIVATE "-framework Cocoa") # C4AppMac.mm
	endif()
	if(HAVE_BACKWARD)
		target_link_libraries(openclonk-server PRIVATE Backward::Backward)
	endif()
endif()

if(NOT OC_PLATFORM_MOBILE)
	add_executable(c4group
		src/c4group/C4GroupMain.cpp
	)
	set_property(TARGET c4group PROPERTY FOLDER "Utilities")
	target_link_libraries(c4group PRIVATE libmisc)

	# Export native tools for later use in cross-compile builds
	if(NOT CMAKE_CROSSCOMPILING)
		export(TARGETS c4group oc-licenses-into-code FILE ${CMAKE_BINARY_DIR}/NativeToolsExport.cmake NAMESPACE native-)
	endif()
endif()

if(OC_PLATFORM_IOS)
	include(OpenClonkIOS)
	oc_configure_ios_client(openclonk)
endif()

############################################################################
# Tests and config.h
############################################################################
if(NOT C4GROUP_TOOL_ONLY AND NOT OC_PLATFORM_MOBILE)
	enable_testing()
	add_subdirectory(tests)
endif()

configure_file(${CMAKE_CURRENT_SOURCE_DIR}/config.h.cmake ${CMAKE_CURRENT_BINARY_DIR}/config.h)
