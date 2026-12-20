# Native build of the OpenClonk engine for Android, invoked by Gradle's
# externalNativeBuild. The engine sources live in the repository root; this
# file only wires up paths and options. See docs/android/README.md.
cmake_minimum_required(VERSION 3.22)
project(openclonk_android CXX C)

# android/app/src/main/cpp -> repository root
get_filename_component(OC_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../../../../.." ABSOLUTE)

if(NOT DEFINED OC_ANDROID_DEPS_PREFIX)
	message(FATAL_ERROR "Set OC_ANDROID_DEPS_PREFIX to the directory containing per-ABI Android dependency prefixes (see docs/android/README.md)")
endif()
# The Android toolchain sets ANDROID_ABI (e.g. arm64-v8a); the prefix layout
# is <prefix>/<abi>/{include,lib,lib/cmake,...}.
list(PREPEND CMAKE_PREFIX_PATH "${OC_ANDROID_DEPS_PREFIX}/${ANDROID_ABI}")
# The NDK toolchain restricts find_* to the NDK sysroot (find root path mode
# ONLY). Add the dependency prefix to the find root path so the prebuilt
# libraries and their CMake package configs are found; host paths stay
# excluded. The toolchain appends its own roots to this list.
list(PREPEND CMAKE_FIND_ROOT_PATH "${OC_ANDROID_DEPS_PREFIX}/${ANDROID_ABI}")

# Host tools (c4group, oc-licenses-into-code) come from a native build.
if(NOT DEFINED IMPORT_NATIVE_TOOLS)
	message(FATAL_ERROR "Set IMPORT_NATIVE_TOOLS to NativeToolsExport.cmake from a native host build")
endif()

add_subdirectory("${OC_ROOT}" openclonk)
