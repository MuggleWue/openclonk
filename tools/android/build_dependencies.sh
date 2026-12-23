#!/usr/bin/env bash
# Cross-build the OpenClonk Android client dependencies with the Android NDK.
#
# Produces the prefix layout expected by android/app/src/main/cpp/CMakeLists.txt:
#   <prefix>/<abi>/include, <prefix>/<abi>/lib, <prefix>/<abi>/lib/cmake
#
# Library strategy: everything static (folded into libmain.so) except SDL3,
# OpenSSL and curl (shared, packaged into the APK by Gradle's syncNativeLibs
# task). libc++_shared.so is copied into the prefix as well.
#
# Usage:
#   export ANDROID_NDK_ROOT=/path/to/android-ndk-r26
#   export OC_ANDROID_PREFIX=/path/to/prefix
#   tools/android/build_dependencies.sh
#
# Optional environment:
#   OC_ANDROID_ABIS    ABIs to build   (default: "arm64-v8a x86_64")
#   OC_ANDROID_API     android-API level (default: 24, matches minSdk)
#   OC_ANDROID_STL     NDK STL         (default: c++_shared)
#   OC_DEPS_WORK       download/build directory (default: ./build/android-deps)
#   JOBS               parallel jobs   (default: nproc)
#
# Status: NOT yet verified against a real NDK. Versions are pinned; checksum
# verification is a recommended hardening step before productive use.
# Keep the SDL3 source directory: Gradle's syncSdlJava task copies the
# SDLActivity Java classes from it (pass it as -PopenclonkSdl3Sources=...).

set -euo pipefail

: "${ANDROID_NDK_ROOT:?Set ANDROID_NDK_ROOT to the Android NDK directory}"
: "${OC_ANDROID_PREFIX:?Set OC_ANDROID_PREFIX to the output prefix directory}"

ABIS="${OC_ANDROID_ABIS:-arm64-v8a x86_64}"
API="${OC_ANDROID_API:-24}"
STL="${OC_ANDROID_STL:-c++_shared}"
WORK="${OC_DEPS_WORK:-$(pwd)/build/android-deps}"
JOBS="${JOBS:-$(nproc 2>/dev/null || echo 4)}"
TOOLCHAIN="$ANDROID_NDK_ROOT/build/cmake/android.toolchain.cmake"

# Pinned dependency versions.
ZLIB_VERSION=1.3.1
LIBPNG_VERSION=1.6.43
LIBJPEG_TURBO_VERSION=3.0.1
FREETYPE_VERSION=2.13.2
HARFBUZZ_VERSION=8.3.0
OPENSSL_VERSION=3.0.13
CURL_VERSION=8.7.1
SDL3_VERSION=3.2.16

ZLIB_URL="https://zlib.net/fossils/zlib-$ZLIB_VERSION.tar.gz"
ZLIB_URL_FALLBACK="https://github.com/madler/zlib/releases/download/v$ZLIB_VERSION/zlib-$ZLIB_VERSION.tar.gz"
LIBPNG_URL="https://download.sourceforge.net/libpng/libpng-$LIBPNG_VERSION.tar.xz"
LIBJPEG_TURBO_URL="https://github.com/libjpeg-turbo/libjpeg-turbo/releases/download/$LIBJPEG_TURBO_VERSION/libjpeg-turbo-$LIBJPEG_TURBO_VERSION.tar.gz"
# The main savannah host is unreliable (frequent 502/connection failures);
# the official mirror redirector is the primary source, the main host serves
# as fallback.
FREETYPE_URL="https://download-mirror.savannah.gnu.org/releases/freetype/freetype-$FREETYPE_VERSION.tar.xz"
FREETYPE_URL_FALLBACK="https://download.savannah.gnu.org/releases/freetype/freetype-$FREETYPE_VERSION.tar.xz"
FREETYPE_URL_FALLBACK2="https://downloads.sourceforge.net/project/freetype/freetype2/$FREETYPE_VERSION/freetype-$FREETYPE_VERSION.tar.xz"
HARFBUZZ_URL="https://github.com/harfbuzz/harfbuzz/releases/download/$HARFBUZZ_VERSION/harfbuzz-$HARFBUZZ_VERSION.tar.xz"
OPENSSL_URL="https://github.com/openssl/openssl/releases/download/openssl-$OPENSSL_VERSION/openssl-$OPENSSL_VERSION.tar.gz"
CURL_URL="https://curl.se/download/curl-$CURL_VERSION.tar.xz"
CURL_URL_FALLBACK="https://github.com/curl/curl/releases/download/curl-${CURL_VERSION//./_}/curl-$CURL_VERSION.tar.xz"
SDL3_URL="https://github.com/libsdl-org/SDL/releases/download/release-$SDL3_VERSION/SDL3-$SDL3_VERSION.tar.gz"

mkdir -p "$WORK/src" "$OC_ANDROID_PREFIX"

fetch() # name url... -> echoes source directory
{
	local name="$1"
	shift
	local url archive dir ok attempt
	dir="$WORK/src/$name"
	if [ ! -d "$dir" ] || [ -z "$(ls -A "$dir" 2>/dev/null)" ]; then
		# Status to stderr: stdout is captured by callers (src=$(fetch ...)).
		# Bash clears set -e inside $( ) subshells, so every failure must be
		# handled explicitly here; a failed download must not go unnoticed.
		echo "== Fetching $name" >&2
		rm -rf "$dir"
		mkdir -p "$dir"
		ok=0
		for url in "$@"; do
			archive="$WORK/src/$(basename "$url")"
			for attempt in 1 2; do
				if [ ! -f "$archive" ]; then
					echo "== Downloading $url" >&2
					if ! curl -fL --retry 3 --connect-timeout 20 -o "$archive.tmp" "$url"; then
						rm -f "$archive.tmp"
						break
					fi
					mv "$archive.tmp" "$archive"
				fi
				if tar -xf "$archive" -C "$dir" --strip-components=1; then
					ok=1
					break 2
				fi
				# Corrupt/partial archive (e.g. from an interrupted download):
				# drop it and retry the same URL once before moving on.
				echo "== Archive $archive is unusable; deleting it" >&2
				rm -f "$archive"
				rm -rf "$dir"
				mkdir -p "$dir"
			done
		done
		if [ "$ok" != 1 ]; then
			echo "ERROR: Could not download and extract $name from any source:" >&2
			printf '  %s\n' "$@" >&2
			return 1
		fi
	fi
	echo "$dir"
}

cmake_android() # abi srcdir builddir [extra cmake args...]
{
	local abi="$1"
	local src="$2" build="$3"
	shift 3
	# CMAKE_FIND_ROOT_PATH limits find_* to the dependency prefix and the
	# NDK sysroot (appended by the toolchain); host paths are never searched.
	# The toolchain keeps the find root path modes at ONLY by default.
	# CMAKE_POLICY_VERSION_MINIMUM: CMake 4.x removed compatibility with
	# projects declaring cmake_minimum_required < 3.5 (libjpeg-turbo declares
	# 2.8.12, freetype 3.0); this flag keeps those projects configurable.
	# Harmless on older CMake versions, which ignore the variable.
	cmake -S "$src" -B "$build" -G Ninja \
		-DCMAKE_POLICY_VERSION_MINIMUM=3.5 \
		-DCMAKE_TOOLCHAIN_FILE="$TOOLCHAIN" \
		-DANDROID_ABI="$abi" \
		-DANDROID_PLATFORM="android-$API" \
		-DANDROID_STL="$STL" \
		-DCMAKE_BUILD_TYPE=Release \
		-DCMAKE_POSITION_INDEPENDENT_CODE=ON \
		-DCMAKE_INSTALL_PREFIX="$OC_ANDROID_PREFIX/$abi" \
		-DCMAKE_PREFIX_PATH="$OC_ANDROID_PREFIX/$abi" \
		-DCMAKE_FIND_ROOT_PATH="$OC_ANDROID_PREFIX/$abi" \
		-DBUILD_TESTING=OFF \
		"$@"
	cmake --build "$build" --parallel "$JOBS"
	cmake --install "$build"
}

build_zlib() # abi
{
	local abi="$1" src
	local build="$WORK/build/zlib-$abi"
	[ -f "$WORK/stamps/zlib-$abi" ] && return 0
	src=$(fetch "zlib-$ZLIB_VERSION" "$ZLIB_URL" "$ZLIB_URL_FALLBACK")
	cmake_android "$abi" "$src" "$build" -DBUILD_SHARED_LIBS=OFF
	touch "$WORK/stamps/zlib-$abi"
}

build_libpng() # abi
{
	local abi="$1" src
	local build="$WORK/build/libpng-$abi"
	[ -f "$WORK/stamps/libpng-$abi" ] && return 0
	src=$(fetch "libpng-$LIBPNG_VERSION" "$LIBPNG_URL")
	cmake_android "$abi" "$src" "$build" \
		-DPNG_SHARED=OFF -DPNG_STATIC=ON -DPNG_TESTS=OFF -DPNG_TOOLS=OFF
	touch "$WORK/stamps/libpng-$abi"
}

build_libjpeg_turbo() # abi
{
	local abi="$1" src
	local build="$WORK/build/libjpeg-turbo-$abi"
	[ -f "$WORK/stamps/libjpeg-turbo-$abi" ] && return 0
	src=$(fetch "libjpeg-turbo-$LIBJPEG_TURBO_VERSION" "$LIBJPEG_TURBO_URL")
	# SIMD is disabled for the bring-up (avoids the nasm dependency on
	# x86_64); enable -DWITH_SIMD=ON for release builds.
	cmake_android "$abi" "$src" "$build" \
		-DENABLE_SHARED=OFF -DENABLE_STATIC=ON -DWITH_SIMD=OFF
	touch "$WORK/stamps/libjpeg-turbo-$abi"
}

build_freetype() # abi
{
	local abi="$1" src
	local build="$WORK/build/freetype-$abi"
	[ -f "$WORK/stamps/freetype-$abi" ] && return 0
	src=$(fetch "freetype-$FREETYPE_VERSION" "$FREETYPE_URL" "$FREETYPE_URL_FALLBACK" "$FREETYPE_URL_FALLBACK2")
	# Built without HarfBuzz to break the circular dependency; HarfBuzz
	# (built next) links against this FreeType. BZip2/Brotli are disabled
	# explicitly so no host libraries get picked up.
	cmake_android "$abi" "$src" "$build" \
		-DBUILD_SHARED_LIBS=OFF -DFT_DISABLE_HARFBUZZ=ON \
		-DFT_DISABLE_BZIP2=ON -DFT_DISABLE_BROTLI=ON
	touch "$WORK/stamps/freetype-$abi"
}

build_harfbuzz() # abi
{
	local abi="$1" src
	local build="$WORK/build/harfbuzz-$abi"
	[ -f "$WORK/stamps/harfbuzz-$abi" ] && return 0
	src=$(fetch "harfbuzz-$HARFBUZZ_VERSION" "$HARFBUZZ_URL")
	cmake_android "$abi" "$src" "$build" \
		-DBUILD_SHARED_LIBS=OFF -DHB_HAVE_FREETYPE=ON -DHB_BUILD_UTILS=OFF
	touch "$WORK/stamps/harfbuzz-$abi"
}

build_openssl() # abi
{
	local abi="$1" target
	[ -f "$WORK/stamps/openssl-$abi" ] && return 0
	local src
	src=$(fetch "openssl-$OPENSSL_VERSION" "$OPENSSL_URL")
	case "$abi" in
		arm64-v8a) target=android-arm64 ;;
		x86_64)    target=android-x86_64 ;;
		*) echo "No OpenSSL target for ABI $abi" >&2; return 1 ;;
	esac
	# OpenSSL builds in-source; use a per-ABI copy so parallel/sequential
	# ABI builds do not pollute each other with foreign object files.
	local build_src="$WORK/build/openssl-$abi-src"
	rm -rf "$build_src"
	cp -a "$src" "$build_src"
	echo "== Building OpenSSL for $abi ($target)"
	# OpenSSL uses its own build system, not CMake. Its Configure only
	# accepts the NDK clang when the NDK's llvm bin directory is on PATH
	# (modern NDKs have no standalone gcc binaries anymore).
	local host_tag
	case "$(uname -s)" in
		Linux)  host_tag=linux-x86_64 ;;
		Darwin) host_tag=darwin-x86_64 ;;
		*)      host_tag=windows-x86_64 ;;
	esac
	(
		cd "$build_src"
		export PATH="$ANDROID_NDK_ROOT/toolchains/llvm/prebuilt/$host_tag/bin:$PATH"
		ANDROID_NDK_ROOT="$ANDROID_NDK_ROOT" ./Configure "$target" \
			-D__ANDROID_API__="$API" \
			--prefix="$OC_ANDROID_PREFIX/$abi" \
			--openssldir="$OC_ANDROID_PREFIX/$abi/ssl" \
			shared no-tests
		make -j"$JOBS"
		make install_sw
	)
	touch "$WORK/stamps/openssl-$abi"
}

build_curl() # abi
{
	local abi="$1" src
	local build="$WORK/build/curl-$abi"
	[ -f "$WORK/stamps/curl-$abi" ] && return 0
	src=$(fetch "curl-$CURL_VERSION" "$CURL_URL" "$CURL_URL_FALLBACK")
	# Shared so the engine links cleanly with its transitive deps
	# (OpenSSL, zlib) resolved at the .so level.
	cmake_android "$abi" "$src" "$build" \
		-DBUILD_SHARED_LIBS=ON -DBUILD_CURL_EXE=OFF \
		-DCURL_USE_OPENSSL=ON -DOPENSSL_ROOT_DIR="$OC_ANDROID_PREFIX/$abi" \
		-DCURL_ZLIB=ON -DCURL_DISABLE_LDAP=ON -DCURL_DISABLE_LDAPS=ON
	touch "$WORK/stamps/curl-$abi"
}

build_sdl3() # abi -> also echoes the SDL3 source dir for syncSdlJava
{
	local abi="$1" src
	local build="$WORK/build/sdl3-$abi"
	[ -f "$WORK/stamps/sdl3-$abi" ] && return 0
	src=$(fetch "SDL3-$SDL3_VERSION" "$SDL3_URL")
	cmake_android "$abi" "$src" "$build" \
		-DSDL_SHARED=ON -DSDL_STATIC=OFF -DSDL_TESTS=OFF -DSDL_EXAMPLES=OFF
	touch "$WORK/stamps/sdl3-$abi"
}

copy_cxx_shared() # abi
{
	local abi="$1"
	[ "$STL" = "c++_shared" ] || return 0
	local host_tag triple src
	case "$(uname -s)" in
		Linux)  host_tag=linux-x86_64 ;;
		Darwin) host_tag=darwin-x86_64 ;;
		*)      host_tag=windows-x86_64 ;;
	esac
	case "$abi" in
		arm64-v8a)   triple=aarch64-linux-android ;;
		x86_64)      triple=x86_64-linux-android ;;
		armeabi-v7a) triple=arm-linux-androideabi ;;
		x86)         triple=i686-linux-android ;;
		*) echo "No libc++ target for ABI $abi" >&2; return 1 ;;
	esac
	# Prefer the sysroot copy used by the NDK toolchain (NDK r26); older
	# NDKs additionally provide the legacy sources/cxx-stl location.
	local sysroot_src="$ANDROID_NDK_ROOT/toolchains/llvm/prebuilt/$host_tag/sysroot/usr/lib/$triple/libc++_shared.so"
	local legacy_src="$ANDROID_NDK_ROOT/sources/cxx-stl/llvm-libc++/libs/$abi/libc++_shared.so"
	if [ -f "$sysroot_src" ]; then
		src="$sysroot_src"
	elif [ -f "$legacy_src" ]; then
		src="$legacy_src"
	else
		echo "ERROR: libc++_shared.so for $abi not found below $ANDROID_NDK_ROOT" >&2
		return 1
	fi
	cp "$src" "$OC_ANDROID_PREFIX/$abi/lib/"
}

mkdir -p "$WORK/stamps" "$WORK/build"
for abi in $ABIS; do
	echo "=== Building dependencies for $abi (android-$API, $STL) ==="
	build_zlib "$abi"
	build_libpng "$abi"
	build_libjpeg_turbo "$abi"
	build_freetype "$abi"
	build_harfbuzz "$abi"
	build_openssl "$abi"
	build_curl "$abi"
	build_sdl3 "$abi"
	copy_cxx_shared "$abi"
done

cat <<EOF

Done. Next steps:
  1. Pack game data:
       python3 tools/android/pack_game_data.py --c4group /path/to/host/c4group
  2. Build the APK (host tools export from a native build required):
       cd android
       ./gradlew -PopenclonkDepsPrefix="$OC_ANDROID_PREFIX" \\
                 -PopenclonkNativeTools=/path/to/host/NativeToolsExport.cmake \\
                 -PopenclonkSdl3Sources="$WORK/src/SDL3-$SDL3_VERSION" \\
                 assembleDebug
EOF
