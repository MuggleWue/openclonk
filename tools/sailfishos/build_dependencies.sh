#!/usr/bin/env bash
# Cross-build the libraries of the OpenClonk SailfishOS client.
#
# Everything is linked statically except OpenAL Soft (its license, the LGPL,
# wants it to be replaceable). Libraries of the system (Wayland, EGL, PulseAudio,
# D-Bus) are only used at run time. For linking, stubs take their place, so no
# SailfishOS SDK is needed; the headers come from the development packages of the host.
#
# Usage:
#   export OC_SAILFISH_PREFIX=/path/to/prefix
#   tools/sailfishos/build_dependencies.sh
#
# Optional environment:
#   OC_DEPS_WORK    download/build directory (default: ./build/sailfishos-deps)
#   JOBS            parallel jobs            (default: nproc)
#
# Needed on Ubuntu 24.04: cmake ninja-build meson pkg-config g++-aarch64-linux-gnu
# libwayland-dev libxkbcommon-dev libegl-dev libgles-dev libpulse-dev libdbus-1-dev
#
# Versions and checksums are those of tools/android/build_dependencies.sh.

set -euo pipefail

: "${OC_SAILFISH_PREFIX:?Set OC_SAILFISH_PREFIX to the output prefix directory}"

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PREFIX="$OC_SAILFISH_PREFIX"
WORK="${OC_DEPS_WORK:-$(pwd)/build/sailfishos-deps}"
JOBS="${JOBS:-$(nproc 2>/dev/null || echo 4)}"
CROSS=aarch64-linux-gnu
STAMPS="$PREFIX/stamps"
BUILD="$WORK/build"
mkdir -p "$PREFIX/lib/pkgconfig" "$PREFIX/include" "$STAMPS" "$BUILD" "$WORK/src"

# Shares the pinned versions and the download function with Android.
ANDROID_SCRIPT="$HERE/../android/build_dependencies.sh"
eval "$(sed -n '/^# Pinned dependency versions/,/^# Everything is rebuilt/p' "$ANDROID_SCRIPT")"
eval "$(sed -n '/^sha256_of()/,/^cmake_android()/p' "$ANDROID_SCRIPT" | sed '$d')"

EPOXY_VERSION=1.5.10
EPOXY_SHA256=a7ced37f4102b745ac86d6a70a9da399cc139ff168ba6b8002b4d8d43c900c15
EPOXY_URL="https://github.com/anholt/libepoxy/archive/refs/tags/$EPOXY_VERSION.tar.gz"

export PKG_CONFIG_LIBDIR="$PREFIX/lib/pkgconfig"
unset PKG_CONFIG_PATH PKG_CONFIG_SYSROOT_DIR

# Runs a build step once per version
once() # name-version function
{
	[ -f "$STAMPS/$1" ] && return 0
	echo "=== $1"
	"$2"
	touch "$STAMPS/$1"
}

cmake_sailfish() # name srcdir [extra cmake args...]
{
	local name="$1" src="$2"
	shift 2
	cmake -S "$src" -B "$BUILD/$name" -G Ninja \
		-DCMAKE_POLICY_VERSION_MINIMUM=3.5 \
		-DCMAKE_TOOLCHAIN_FILE="$HERE/toolchain.cmake" \
		-DCMAKE_BUILD_TYPE=Release \
		-DCMAKE_POSITION_INDEPENDENT_CODE=ON \
		-DCMAKE_INSTALL_PREFIX="$PREFIX" \
		-DCMAKE_INSTALL_LIBDIR=lib \
		-DCMAKE_PREFIX_PATH="$PREFIX" \
		-DCMAKE_FIND_ROOT_PATH="$PREFIX" \
		-DBUILD_SHARED_LIBS=OFF \
		-DBUILD_TESTING=OFF \
		"$@"
	cmake --build "$BUILD/$name" --parallel "$JOBS"
	cmake --install "$BUILD/$name"
}

stub() # name soname pkg-config-name version [symbols...]
{
	local name="$1" soname="$2" package="$3" version="$4" symbol
	shift 4
	{
		for symbol in "$@"; do echo "void $symbol(void) {}"; done
	} > "$BUILD/$name.c"
	"$CROSS-gcc" -shared -fPIC -fno-builtin -Wl,-soname,"$soname" -o "$PREFIX/lib/$soname" "$BUILD/$name.c"
	ln -sf "$soname" "$PREFIX/lib/lib$name.so"
	cat > "$PREFIX/lib/pkgconfig/$package.pc" <<-PC
		Name: $package
		Description: stand-in for the library of the system
		Version: $version
		Libs: -L$PREFIX/lib -l$name
		Cflags: -I$PREFIX/include
	PC
}

build_system_stubs()
{
	local header
	for header in wayland-client.h wayland-client-core.h wayland-client-protocol.h wayland-util.h \
		wayland-version.h wayland-cursor.h wayland-egl.h wayland-egl-core.h \
		xkbcommon EGL GLES2 GLES3 KHR pulse; do
		cp -rL "/usr/include/$header" "$PREFIX/include/"
	done
	# D-Bus is loaded at run time and needs no stub. The types are the same on all 64-bit systems.
	cp -rL /usr/include/dbus-1.0/dbus "$PREFIX/include/"
	cp "/usr/lib/$(dpkg-architecture -qDEB_HOST_MULTIARCH)/dbus-1.0/include/dbus/dbus-arch-deps.h" "$PREFIX/include/dbus/"
	# The functions and tables that src/platform/C4Sailfish.cpp uses
	stub wayland-client libwayland-client.so.0 wayland-client 1.22.0 \
		wl_proxy_marshal_flags wl_proxy_add_listener wl_proxy_destroy wl_proxy_get_version \
		wl_proxy_set_user_data wl_proxy_get_user_data wl_display_roundtrip wl_display_flush \
		wl_registry_interface wl_shell_interface wl_shell_surface_interface wl_surface_interface \
		wl_output_interface wl_seat_interface
	stub wayland-cursor libwayland-cursor.so.0 wayland-cursor 1.22.0
	stub wayland-egl libwayland-egl.so.1 wayland-egl 18.1.0
	stub xkbcommon libxkbcommon.so.0 xkbcommon 1.3.1
	stub EGL libEGL.so.1 egl 1.5
	stub pulse libpulse.so.0 libpulse 14.2
}

build_zlib() { cmake_sailfish zlib "$(fetch "zlib-$ZLIB_VERSION" "$ZLIB_SHA256" "$ZLIB_URL" "$ZLIB_URL_FALLBACK")"
	rm -f "$PREFIX"/lib/libz.so*; }
build_libpng() { cmake_sailfish libpng "$(fetch "libpng-$LIBPNG_VERSION" "$LIBPNG_SHA256" "$LIBPNG_URL")" \
	-DPNG_SHARED=OFF -DPNG_STATIC=ON -DPNG_TESTS=OFF -DPNG_TOOLS=OFF; }
build_libjpeg() { cmake_sailfish libjpeg "$(fetch "libjpeg-turbo-$LIBJPEG_TURBO_VERSION" "$LIBJPEG_TURBO_SHA256" "$LIBJPEG_TURBO_URL")" \
	-DENABLE_SHARED=OFF -DENABLE_STATIC=ON; }
build_freetype() { cmake_sailfish freetype "$(fetch "freetype-$FREETYPE_VERSION" "$FREETYPE_SHA256" "$FREETYPE_URL" "$FREETYPE_URL_FALLBACK" "$FREETYPE_URL_FALLBACK2")" \
	-DFT_DISABLE_HARFBUZZ=ON -DFT_DISABLE_BZIP2=ON -DFT_DISABLE_BROTLI=ON; }
build_harfbuzz() { cmake_sailfish harfbuzz "$(fetch "harfbuzz-$HARFBUZZ_VERSION" "$HARFBUZZ_SHA256" "$HARFBUZZ_URL")" \
	-DHB_HAVE_FREETYPE=ON -DHB_BUILD_UTILS=OFF -DHB_BUILD_SUBSET=OFF \
	-DHB_BUILD_RASTER=OFF -DHB_BUILD_VECTOR=OFF -DHB_BUILD_GPU=OFF; }
build_openssl()
{
	local src
	src="$(fetch "openssl-$OPENSSL_VERSION" "$OPENSSL_SHA256" "$OPENSSL_URL")"
	rm -rf "$BUILD/openssl"
	cp -a "$src" "$BUILD/openssl"
	(
		cd "$BUILD/openssl"
		./Configure linux-aarch64 --cross-compile-prefix="$CROSS-" --prefix="$PREFIX" --libdir=lib \
			--openssldir=/etc/pki/tls no-shared no-tests no-apps no-docs no-module no-legacy
		make -j"$JOBS"
		make install_dev
	)
}
build_curl() { cmake_sailfish curl "$(fetch "curl-$CURL_VERSION" "$CURL_SHA256" "$CURL_URL" "$CURL_URL_FALLBACK")" \
	-DBUILD_CURL_EXE=OFF -DCURL_USE_OPENSSL=ON -DOPENSSL_ROOT_DIR="$PREFIX" -DOPENSSL_USE_STATIC_LIBS=ON \
	-DCURL_ZLIB=ON -DCURL_BROTLI=OFF -DCURL_ZSTD=OFF -DUSE_LIBIDN2=OFF -DHTTP_ONLY=ON \
	-DCURL_USE_LIBPSL=OFF -DCURL_USE_LIBSSH2=OFF -DUSE_NGHTTP2=OFF \
	-DCURL_CA_BUNDLE=/etc/pki/tls/certs/ca-bundle.crt -DCURL_CA_PATH=none; }
build_sdl3() { cmake_sailfish sdl3 "$(fetch "SDL3-$SDL3_VERSION" "$SDL3_SHA256" "$SDL3_URL")" \
	-DSDL_SHARED=OFF -DSDL_STATIC=ON -DSDL_TESTS=OFF -DSDL_EXAMPLES=OFF \
	-DSDL_WAYLAND=ON -DSDL_WAYLAND_SHARED=ON -DSDL_WAYLAND_LIBDECOR=OFF -DSDL_X11=OFF -DSDL_KMSDRM=OFF \
	-DSDL_OPENGL=OFF -DSDL_OPENGLES=ON -DSDL_VULKAN=OFF -DSDL_GPU=OFF -DSDL_RENDER=OFF -DSDL_CAMERA=OFF \
	-DSDL_AUDIO=OFF -DSDL_DBUS=OFF -DSDL_IBUS=OFF -DSDL_LIBUDEV=OFF; }
build_ogg() { cmake_sailfish ogg "$(fetch "ogg-$OGG_VERSION" "$OGG_SHA256" "$OGG_URL" "$OGG_URL_FALLBACK")" -DINSTALL_DOCS=OFF; }
build_vorbis() { cmake_sailfish vorbis "$(fetch "vorbis-$VORBIS_VERSION" "$VORBIS_SHA256" "$VORBIS_URL" "$VORBIS_URL_FALLBACK")"; }
build_openal() { cmake_sailfish openal "$(fetch "openal-$OPENAL_VERSION" "$OPENAL_SHA256" "$OPENAL_URL")" \
	-DCMAKE_CXX_SCAN_FOR_MODULES=OFF -DLIBTYPE=SHARED -DALSOFT_DLOPEN=ON -DALSOFT_REQUIRE_PULSEAUDIO=ON \
	-DALSOFT_BACKEND_PIPEWIRE=OFF -DALSOFT_BACKEND_ALSA=OFF -DALSOFT_BACKEND_OSS=OFF -DALSOFT_BACKEND_JACK=OFF \
	-DALSOFT_BACKEND_SNDIO=OFF -DALSOFT_BACKEND_PORTAUDIO=OFF -DALSOFT_BACKEND_SDL2=OFF -DALSOFT_BACKEND_SDL3=OFF \
	-DALSOFT_BACKEND_WAVE=OFF -DALSOFT_RTKIT=OFF -DALSOFT_STATIC_LIBGCC=ON -DALSOFT_STATIC_STDCXX=ON \
	-DALSOFT_UTILS=OFF -DALSOFT_EXAMPLES=OFF -DALSOFT_ENABLE_MODULES=OFF \
	-DALSOFT_INSTALL_CONFIG=OFF -DALSOFT_INSTALL_HRTF_DATA=OFF -DALSOFT_INSTALL_AMBDEC_PRESETS=OFF; }
build_epoxy()
{
	local src
	src="$(fetch "epoxy-$EPOXY_VERSION" "$EPOXY_SHA256" "$EPOXY_URL")"
	cat > "$BUILD/meson-cross.txt" <<-CROSSFILE
		[binaries]
		c = '$CROSS-gcc'
		ar = '$CROSS-ar'
		strip = '$CROSS-strip'
		pkg-config = 'pkg-config'
		[properties]
		pkg_config_libdir = '$PREFIX/lib/pkgconfig'
		[host_machine]
		system = 'linux'
		cpu_family = 'aarch64'
		cpu = 'aarch64'
		endian = 'little'
	CROSSFILE
	rm -rf "$BUILD/epoxy"
	meson setup "$BUILD/epoxy" "$src" --cross-file "$BUILD/meson-cross.txt" --prefix "$PREFIX" --libdir lib \
		--buildtype release --default-library static -Dglx=no -Degl=yes -Dx11=false -Dtests=false -Dc_args="-I$PREFIX/include -fPIC"
	meson install -C "$BUILD/epoxy"
}

once "system-stubs-2" build_system_stubs
once "zlib-$ZLIB_VERSION" build_zlib
once "libpng-$LIBPNG_VERSION" build_libpng
once "libjpeg-turbo-$LIBJPEG_TURBO_VERSION" build_libjpeg
once "freetype-$FREETYPE_VERSION" build_freetype
once "harfbuzz-$HARFBUZZ_VERSION" build_harfbuzz
once "openssl-$OPENSSL_VERSION" build_openssl
once "curl-$CURL_VERSION" build_curl
once "sdl3-$SDL3_VERSION" build_sdl3
once "ogg-$OGG_VERSION" build_ogg
once "vorbis-$VORBIS_VERSION" build_vorbis
once "openal-$OPENAL_VERSION" build_openal
once "epoxy-$EPOXY_VERSION" build_epoxy

echo "Libraries for SailfishOS are in $PREFIX"
