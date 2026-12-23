#!/usr/bin/env bash
# Cross-build the OpenClonk Android client dependencies with the Android NDK.
#
# Produces the prefix layout expected by android/app/src/main/cpp/CMakeLists.txt:
#   <prefix>/<abi>/include, <prefix>/<abi>/lib, <prefix>/<abi>/lib/cmake
#
# Library strategy: everything static (folded into libmain.so) except SDL3,
# OpenAL Soft (its license, the LGPL, wants it to be replaceable),
# OpenSSL and curl (shared, packaged into the APK by Gradle's syncNativeLibs
# task). libc++_shared.so is copied into the prefix as well.
#
# Usage:
#   export ANDROID_NDK_ROOT=/path/to/android-ndk-r28c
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
# Versions and SHA-256 checksums of all downloads are pinned: after changing a
# version, change its checksum as well (compare it with the one the project
# publishes, if it does).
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
ZLIB_VERSION=1.3.2
ZLIB_SHA256=bb329a0a2cd0274d05519d61c667c062e06990d72e125ee2dfa8de64f0119d16
LIBPNG_VERSION=1.6.59
LIBPNG_SHA256=d80dd2a38a37f803cb9b6ac7b14bd6e74ddc3b654780a8380bdf93523fdb4389
LIBJPEG_TURBO_VERSION=3.2.2
LIBJPEG_TURBO_SHA256=6d47c2b56790451c118a7a5d6a905c7a0f0ca51ba7adeaf5321f576d95ed385a
FREETYPE_VERSION=2.14.3
FREETYPE_SHA256=36bc4f1cc413335368ee656c42afca65c5a3987e8768cc28cf11ba775e785a5f
HARFBUZZ_VERSION=15.2.0
HARFBUZZ_SHA256=e2ec49090744383cdbe7df808c1cedaafba06a97be8dc4211fe546ba585f12cb
# (3.5 is the version with long-term support, until 2030)
OPENSSL_VERSION=3.5.10
OPENSSL_SHA256=809c73022dfbda5dc7c6c6908cb838d59cbbace61c02f4e6b5cbf0b3c456ca03
CURL_VERSION=8.24.0
CURL_SHA256=fc2186817a3966cc99567da5d7284bcd5ed0538d654a634f666ebeeeebe4b174
# (keep in sync with android/app/build.gradle.kts and .github/workflows/ci.yml)
SDL3_VERSION=3.4.22
SDL3_SHA256=60311d7eb782ba4db8dcf29c01c25e04071973a464a31dd96016dcdbe3ec9427
OGG_VERSION=1.3.6
OGG_SHA256=5c8253428e181840cd20d41f3ca16557a9cc04bad4a3d04cce84808677fa1061
VORBIS_VERSION=1.3.7
VORBIS_SHA256=b33cc4934322bcbf6efcbacf49e3ca01aadbea4114ec9589d1b1e9d20f72954b
OPENAL_VERSION=1.25.2
OPENAL_SHA256=fb27e5839aa11f0e5b9d33756965291fad5d6909ab928ea1f796f4a1a6877894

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
OGG_URL="https://github.com/xiph/ogg/releases/download/v$OGG_VERSION/libogg-$OGG_VERSION.tar.xz"
OGG_URL_FALLBACK="https://downloads.xiph.org/releases/ogg/libogg-$OGG_VERSION.tar.xz"
VORBIS_URL="https://github.com/xiph/vorbis/releases/download/v$VORBIS_VERSION/libvorbis-$VORBIS_VERSION.tar.xz"
VORBIS_URL_FALLBACK="https://downloads.xiph.org/releases/vorbis/libvorbis-$VORBIS_VERSION.tar.xz"
OPENAL_URL="https://github.com/kcat/openal-soft/archive/refs/tags/$OPENAL_VERSION.tar.gz"

# Everything is rebuilt when the NDK changes
NDK_REVISION="$(sed -n 's/^Pkg.Revision *= *//p' "$ANDROID_NDK_ROOT/source.properties" 2>/dev/null || true)"
STAMPS="$WORK/stamps/ndk-${NDK_REVISION:-unknown}"
BUILD="$WORK/build/ndk-${NDK_REVISION:-unknown}"

mkdir -p "$WORK/src" "$STAMPS" "$BUILD" "$OC_ANDROID_PREFIX"

sha256_of() # file
{
	if command -v sha256sum >/dev/null 2>&1; then
		sha256sum "$1" | cut -d' ' -f1
	else
		shasum -a 256 "$1" | cut -d' ' -f1
	fi
}

fetch() # name sha256 url... -> echoes source directory
{
	local name="$1" checksum="$2"
	shift 2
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
				if [ "$(sha256_of "$archive")" != "$checksum" ]; then
					echo "== Checksum of $archive is wrong" >&2
				elif tar -xf "$archive" -C "$dir" --strip-components=1; then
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
	local build="$BUILD/zlib-$ZLIB_VERSION-$abi"
	[ -f "$STAMPS/zlib-$ZLIB_VERSION-$abi" ] && return 0
	src=$(fetch "zlib-$ZLIB_VERSION" "$ZLIB_SHA256" "$ZLIB_URL" "$ZLIB_URL_FALLBACK")
	cmake_android "$abi" "$src" "$build" -DBUILD_SHARED_LIBS=OFF
	touch "$STAMPS/zlib-$ZLIB_VERSION-$abi"
}

build_libpng() # abi
{
	local abi="$1" src
	local build="$BUILD/libpng-$LIBPNG_VERSION-$abi"
	[ -f "$STAMPS/libpng-$LIBPNG_VERSION-$abi" ] && return 0
	src=$(fetch "libpng-$LIBPNG_VERSION" "$LIBPNG_SHA256" "$LIBPNG_URL")
	cmake_android "$abi" "$src" "$build" \
		-DPNG_SHARED=OFF -DPNG_STATIC=ON -DPNG_TESTS=OFF -DPNG_TOOLS=OFF
	touch "$STAMPS/libpng-$LIBPNG_VERSION-$abi"
}

build_libjpeg_turbo() # abi
{
	local abi="$1" src
	local build="$BUILD/libjpeg-turbo-$LIBJPEG_TURBO_VERSION-$abi"
	[ -f "$STAMPS/libjpeg-turbo-$LIBJPEG_TURBO_VERSION-$abi" ] && return 0
	src=$(fetch "libjpeg-turbo-$LIBJPEG_TURBO_VERSION" "$LIBJPEG_TURBO_SHA256" "$LIBJPEG_TURBO_URL")
	# SIMD is disabled for the bring-up (avoids the nasm dependency on
	# x86_64); enable -DWITH_SIMD=ON for release builds.
	cmake_android "$abi" "$src" "$build" \
		-DENABLE_SHARED=OFF -DENABLE_STATIC=ON -DWITH_SIMD=OFF
	touch "$STAMPS/libjpeg-turbo-$LIBJPEG_TURBO_VERSION-$abi"
}

build_freetype() # abi
{
	local abi="$1" src
	local build="$BUILD/freetype-$FREETYPE_VERSION-$abi"
	[ -f "$STAMPS/freetype-$FREETYPE_VERSION-$abi" ] && return 0
	src=$(fetch "freetype-$FREETYPE_VERSION" "$FREETYPE_SHA256" "$FREETYPE_URL" "$FREETYPE_URL_FALLBACK" "$FREETYPE_URL_FALLBACK2")
	# Built without HarfBuzz to break the circular dependency; HarfBuzz
	# (built next) links against this FreeType. BZip2/Brotli are disabled
	# explicitly so no host libraries get picked up.
	cmake_android "$abi" "$src" "$build" \
		-DBUILD_SHARED_LIBS=OFF -DFT_DISABLE_HARFBUZZ=ON \
		-DFT_DISABLE_BZIP2=ON -DFT_DISABLE_BROTLI=ON
	touch "$STAMPS/freetype-$FREETYPE_VERSION-$abi"
}

build_harfbuzz() # abi
{
	local abi="$1" src
	local build="$BUILD/harfbuzz-$HARFBUZZ_VERSION-$abi"
	[ -f "$STAMPS/harfbuzz-$HARFBUZZ_VERSION-$abi" ] && return 0
	src=$(fetch "harfbuzz-$HARFBUZZ_VERSION" "$HARFBUZZ_SHA256" "$HARFBUZZ_URL")
	cmake_android "$abi" "$src" "$build" \
		-DBUILD_SHARED_LIBS=OFF -DHB_HAVE_FREETYPE=ON -DHB_BUILD_UTILS=OFF \
		-DHB_BUILD_SUBSET=OFF -DHB_BUILD_RASTER=OFF -DHB_BUILD_VECTOR=OFF -DHB_BUILD_GPU=OFF
	touch "$STAMPS/harfbuzz-$HARFBUZZ_VERSION-$abi"
}

build_openssl() # abi
{
	local abi="$1" target
	[ -f "$STAMPS/openssl-$OPENSSL_VERSION-$abi" ] && return 0
	local src
	src=$(fetch "openssl-$OPENSSL_VERSION" "$OPENSSL_SHA256" "$OPENSSL_URL")
	case "$abi" in
		arm64-v8a) target=android-arm64 ;;
		x86_64)    target=android-x86_64 ;;
		*) echo "No OpenSSL target for ABI $abi" >&2; return 1 ;;
	esac
	# OpenSSL builds in-source; use a per-ABI copy so parallel/sequential
	# ABI builds do not pollute each other with foreign object files.
	local build_src="$BUILD/openssl-$abi-src"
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
	touch "$STAMPS/openssl-$OPENSSL_VERSION-$abi"
}

build_curl() # abi
{
	local abi="$1" src
	local build="$BUILD/curl-$CURL_VERSION-$abi"
	[ -f "$STAMPS/curl-$CURL_VERSION-$abi" ] && return 0
	src=$(fetch "curl-$CURL_VERSION" "$CURL_SHA256" "$CURL_URL" "$CURL_URL_FALLBACK")
	# Shared so the engine links cleanly with its transitive deps
	# (OpenSSL, zlib) resolved at the .so level.
	cmake_android "$abi" "$src" "$build" \
		-DBUILD_SHARED_LIBS=ON -DBUILD_CURL_EXE=OFF \
		-DCURL_USE_OPENSSL=ON -DOPENSSL_ROOT_DIR="$OC_ANDROID_PREFIX/$abi" \
		-DCURL_ZLIB=ON -DCURL_DISABLE_LDAP=ON -DCURL_DISABLE_LDAPS=ON \
		-DCURL_USE_LIBPSL=OFF -DCURL_USE_LIBSSH2=OFF -DUSE_NGHTTP2=OFF
	touch "$STAMPS/curl-$CURL_VERSION-$abi"
}

build_sdl3() # abi -> also echoes the SDL3 source dir for syncSdlJava
{
	local abi="$1" src
	local build="$BUILD/sdl3-$SDL3_VERSION-$abi"
	[ -f "$STAMPS/sdl3-$SDL3_VERSION-$abi" ] && return 0
	src=$(fetch "SDL3-$SDL3_VERSION" "$SDL3_SHA256" "$SDL3_URL")
	cmake_android "$abi" "$src" "$build" \
		-DSDL_SHARED=ON -DSDL_STATIC=OFF -DSDL_TESTS=OFF -DSDL_EXAMPLES=OFF
	touch "$STAMPS/sdl3-$SDL3_VERSION-$abi"
}

build_ogg() # abi
{
	local abi="$1" src
	local build="$BUILD/ogg-$OGG_VERSION-$abi"
	[ -f "$STAMPS/ogg-$OGG_VERSION-$abi" ] && return 0
	src=$(fetch "ogg-$OGG_VERSION" "$OGG_SHA256" "$OGG_URL" "$OGG_URL_FALLBACK")
	cmake_android "$abi" "$src" "$build" -DBUILD_SHARED_LIBS=OFF -DINSTALL_DOCS=OFF
	touch "$STAMPS/ogg-$OGG_VERSION-$abi"
}

build_vorbis() # abi
{
	local abi="$1" src
	local build="$BUILD/vorbis-$VORBIS_VERSION-$abi"
	[ -f "$STAMPS/vorbis-$VORBIS_VERSION-$abi" ] && return 0
	src=$(fetch "vorbis-$VORBIS_VERSION" "$VORBIS_SHA256" "$VORBIS_URL" "$VORBIS_URL_FALLBACK")
	cmake_android "$abi" "$src" "$build" -DBUILD_SHARED_LIBS=OFF
	touch "$STAMPS/vorbis-$VORBIS_VERSION-$abi"
}

build_openal() # abi
{
	local abi="$1" src
	local build="$BUILD/openal-$OPENAL_VERSION-$abi"
	[ -f "$STAMPS/openal-$OPENAL_VERSION-$abi" ] && return 0
	src=$(fetch "openal-$OPENAL_VERSION" "$OPENAL_SHA256" "$OPENAL_URL")
	# OpenSL ES is part of every Android version the app supports and follows
	# the output device (speaker, headphones, Bluetooth) by itself.
	# Without the scan for C++ modules, new versions of CMake would try to
	# compile the standard library module of the host compiler for Android.
	cmake_android "$abi" "$src" "$build" -DCMAKE_CXX_SCAN_FOR_MODULES=OFF \
		-DLIBTYPE=SHARED -DALSOFT_REQUIRE_OPENSL=ON -DALSOFT_BACKEND_WAVE=OFF \
		-DALSOFT_UTILS=OFF -DALSOFT_EXAMPLES=OFF -DALSOFT_ENABLE_MODULES=OFF \
		-DALSOFT_INSTALL_CONFIG=OFF -DALSOFT_INSTALL_HRTF_DATA=OFF \
		-DALSOFT_INSTALL_AMBDEC_PRESETS=OFF
	touch "$STAMPS/openal-$OPENAL_VERSION-$abi"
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
	build_ogg "$abi"
	build_vorbis "$abi"
	build_openal "$abi"
	copy_cxx_shared "$abi"
done

# Tells Gradle that the libraries are those of this version of the script
sha256_of "${BASH_SOURCE[0]}" > "$OC_ANDROID_PREFIX/dependencies.sha256"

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
