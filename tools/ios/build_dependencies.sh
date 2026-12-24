#!/usr/bin/env bash
# Cross-build the libraries for the OpenClonk app for iPhone and iPad on a Mac.
#
# Everything is static, except OpenAL Soft: its license, the LGPL, wants it to
# be replaceable, so it becomes a framework inside the app.
#
# Usage:
#   OC_IOS_PREFIX=/path/to/prefix tools/ios/build_dependencies.sh [simulator|device]
#
# Optional environment:
#   OC_IOS_ARCH                 arm64 (default), or x86_64 for the simulator on Intel Macs
#   OC_IOS_DEPLOYMENT_TARGET    oldest supported system (default: 16.3)
#   OC_DEPS_WORK                download/build directory (default: build/ios/deps)
#   JOBS                        parallel jobs
#
# Versions and checksums are those of tools/android/build_dependencies.sh.

set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
PLATFORM="${1:-simulator}"
ARCH="${OC_IOS_ARCH:-arm64}"
TARGET="${OC_IOS_DEPLOYMENT_TARGET:-16.3}"
: "${OC_IOS_PREFIX:?Set OC_IOS_PREFIX to the output prefix directory}"
WORK="${OC_DEPS_WORK:-$ROOT/build/ios/deps}"
JOBS="${JOBS:-$(sysctl -n hw.ncpu 2>/dev/null || echo 4)}"

case "$PLATFORM-$ARCH" in
	simulator-arm64)  SDK=iphonesimulator OPENSSL_TARGET=iossimulator-arm64-xcrun ;;
	simulator-x86_64) SDK=iphonesimulator OPENSSL_TARGET=iossimulator-x86_64-xcrun ;;
	device-arm64)     SDK=iphoneos        OPENSSL_TARGET=ios64-xcrun ;;
	*) echo "Unknown platform: $PLATFORM $ARCH" >&2; exit 1 ;;
esac
if [ "$SDK" = iphoneos ]; then MIN_VERSION_FLAG="-miphoneos-version-min=$TARGET"; else MIN_VERSION_FLAG="-mios-simulator-version-min=$TARGET"; fi
SDK_PATH="$(xcrun --sdk "$SDK" --show-sdk-path)"

# The pinned versions, checksums and addresses of the Android build
eval "$(grep -E '^[A-Z0-9_]+_(VERSION|SHA256|URL|URL_FALLBACK[0-9]*)=' "$ROOT/tools/android/build_dependencies.sh")"

BUILD="$WORK/build/$PLATFORM-$ARCH"
STAMPS="$OC_IOS_PREFIX/stamps"
mkdir -p "$WORK/src" "$BUILD" "$STAMPS"

fetch() # name sha256 url... -> SRC
{
	local name="$1" checksum="$2" url archive
	shift 2
	SRC="$WORK/src/$name"
	[ -f "$SRC/.complete" ] && return 0
	for url in "$@"; do
		archive="$WORK/src/$name.archive"
		echo "== Downloading $url"
		curl -fL --retry 3 --connect-timeout 20 -o "$archive" "$url" || continue
		if [ "$(shasum -a 256 "$archive" | cut -d' ' -f1)" != "$checksum" ]; then
			echo "== The checksum of $url is wrong" >&2
			continue
		fi
		rm -rf "$SRC"
		mkdir -p "$SRC"
		tar -xf "$archive" -C "$SRC" --strip-components=1
		rm "$archive"
		touch "$SRC/.complete"
		return 0
	done
	echo "ERROR: could not download $name" >&2
	return 1
}

build() # name version cmake-args...
{
	local name="$1" version="$2"
	shift 2
	local stamp="$STAMPS/$name-$version"
	[ -f "$stamp" ] && return 0
	echo "=== $name $version ($PLATFORM $ARCH)"
	# find_* only sees our libraries and the iOS SDK, not those of the Mac.
	cmake -S "$SRC" -B "$BUILD/$name" -G Ninja \
		-DCMAKE_POLICY_VERSION_MINIMUM=3.5 \
		-DCMAKE_SYSTEM_NAME=iOS \
		-DCMAKE_OSX_SYSROOT="$SDK_PATH" \
		-DCMAKE_OSX_ARCHITECTURES="$ARCH" \
		-DCMAKE_SYSTEM_PROCESSOR="$ARCH" \
		-DCMAKE_OSX_DEPLOYMENT_TARGET="$TARGET" \
		-DCMAKE_MACOSX_BUNDLE=OFF \
		-DCMAKE_BUILD_TYPE=Release \
		-DCMAKE_INSTALL_PREFIX="$OC_IOS_PREFIX" \
		-DCMAKE_INSTALL_LIBDIR=lib \
		-DCMAKE_PREFIX_PATH="$OC_IOS_PREFIX" \
		-DCMAKE_FIND_ROOT_PATH="$OC_IOS_PREFIX;$SDK_PATH" \
		-DCMAKE_FIND_ROOT_PATH_MODE_LIBRARY=ONLY \
		-DCMAKE_FIND_ROOT_PATH_MODE_INCLUDE=ONLY \
		-DCMAKE_FIND_ROOT_PATH_MODE_PACKAGE=ONLY \
		-DBUILD_SHARED_LIBS=OFF -DBUILD_TESTING=OFF \
		"$@"
	cmake --build "$BUILD/$name" --parallel "$JOBS"
	cmake --install "$BUILD/$name"
	touch "$stamp"
}

fetch zlib "$ZLIB_SHA256" "$ZLIB_URL_FALLBACK" "$ZLIB_URL"
build zlib "$ZLIB_VERSION" -DZLIB_BUILD_SHARED=OFF -DZLIB_BUILD_TESTING=OFF

fetch libpng "$LIBPNG_SHA256" "$LIBPNG_URL"
build libpng "$LIBPNG_VERSION" -DPNG_SHARED=OFF -DPNG_STATIC=ON -DPNG_FRAMEWORK=OFF -DPNG_TESTS=OFF -DPNG_TOOLS=OFF

fetch libjpeg-turbo "$LIBJPEG_TURBO_SHA256" "$LIBJPEG_TURBO_URL"
build libjpeg-turbo "$LIBJPEG_TURBO_VERSION" -DENABLE_SHARED=OFF -DENABLE_STATIC=ON -DWITH_SIMD=OFF -DWITH_TURBOJPEG=OFF -DWITH_TOOLS=OFF -DWITH_TESTS=OFF

fetch freetype "$FREETYPE_SHA256" "$FREETYPE_URL" "$FREETYPE_URL_FALLBACK" "$FREETYPE_URL_FALLBACK2"
build freetype "$FREETYPE_VERSION" -DFT_DISABLE_HARFBUZZ=ON -DFT_DISABLE_BZIP2=ON -DFT_DISABLE_BROTLI=ON

fetch harfbuzz "$HARFBUZZ_SHA256" "$HARFBUZZ_URL"
build harfbuzz "$HARFBUZZ_VERSION" -DHB_HAVE_FREETYPE=ON -DHB_HAVE_CORETEXT=OFF -DHB_BUILD_UTILS=OFF \
	-DHB_BUILD_SUBSET=OFF -DHB_BUILD_RASTER=OFF -DHB_BUILD_VECTOR=OFF -DHB_BUILD_GPU=OFF

if [ ! -f "$STAMPS/openssl-$OPENSSL_VERSION" ]; then
	fetch openssl "$OPENSSL_SHA256" "$OPENSSL_URL"
	echo "=== openssl $OPENSSL_VERSION ($PLATFORM $ARCH)"
	rm -rf "$BUILD/openssl"
	mkdir -p "$BUILD/openssl"
	(
		cd "$BUILD/openssl"
		"$SRC/Configure" "$OPENSSL_TARGET" "$MIN_VERSION_FLAG" \
			--prefix="$OC_IOS_PREFIX" --openssldir="$OC_IOS_PREFIX/ssl" --libdir=lib \
			no-shared no-module no-tests no-apps no-docs
		make -j"$JOBS"
		make install_dev
	) > "$BUILD/openssl.log" 2>&1 || { tail -50 "$BUILD/openssl.log"; exit 1; }
	touch "$STAMPS/openssl-$OPENSSL_VERSION"
fi

# The system checks the certificates (SecTrust)
fetch curl "$CURL_SHA256" "$CURL_URL_FALLBACK" "$CURL_URL"
build curl "$CURL_VERSION" -DBUILD_STATIC_LIBS=ON -DBUILD_CURL_EXE=OFF -DBUILD_LIBCURL_DOCS=OFF -DBUILD_MISC_DOCS=OFF -DENABLE_CURL_MANUAL=OFF \
	-DCURL_USE_OPENSSL=ON -DOPENSSL_ROOT_DIR="$OC_IOS_PREFIX" -DOPENSSL_USE_STATIC_LIBS=ON -DUSE_APPLE_SECTRUST=ON \
	-DCURL_ZLIB=ON -DCURL_BROTLI=OFF -DCURL_ZSTD=OFF -DCURL_DISABLE_LDAP=ON -DCURL_DISABLE_LDAPS=ON \
	-DCURL_USE_LIBPSL=OFF -DCURL_USE_LIBSSH2=OFF -DUSE_NGHTTP2=OFF -DUSE_LIBIDN2=OFF

fetch sdl3 "$SDL3_SHA256" "$SDL3_URL"
# Apple wants an explanation for each access to the camera, Bluetooth (part of HIDAPI) and
# motion sensors that an app contains, even if it is not used. Game controllers work without.
build sdl3 "$SDL3_VERSION" -DSDL_SHARED=OFF -DSDL_STATIC=ON -DSDL_TESTS=OFF -DSDL_EXAMPLES=OFF \
	-DSDL_CAMERA=OFF -DSDL_HIDAPI=OFF -DSDL_SENSOR=OFF

fetch ogg "$OGG_SHA256" "$OGG_URL" "$OGG_URL_FALLBACK"
build ogg "$OGG_VERSION" -DINSTALL_DOCS=OFF

fetch vorbis "$VORBIS_SHA256" "$VORBIS_URL" "$VORBIS_URL_FALLBACK"
build vorbis "$VORBIS_VERSION"

fetch openal "$OPENAL_SHA256" "$OPENAL_URL"
# Apple's operator new fails for alignments smaller than a pointer, which
# OpenAL Soft asks for when it creates sound effects such as echo.
sed -i.orig 's/AlignVal = std::align_val_t{Alignment};/AlignVal = std::align_val_t{std::max(Alignment, sizeof(void*))};/' "$SRC/common/almalloc.h"
grep -q 'max(Alignment, sizeof(void\*))' "$SRC/common/almalloc.h"
# (Its check for blocking calls in the audio thread fails with Xcode 26.)
build openal "$OPENAL_VERSION" -DCMAKE_CXX_SCAN_FOR_MODULES=OFF -DHAVE_WFUNCTION_EFFECTS=OFF \
	-DLIBTYPE=SHARED -DALSOFT_REQUIRE_COREAUDIO=ON -DALSOFT_BACKEND_WAVE=OFF \
	-DALSOFT_UTILS=OFF -DALSOFT_EXAMPLES=OFF -DALSOFT_ENABLE_MODULES=OFF \
	-DALSOFT_INSTALL_CONFIG=OFF -DALSOFT_INSTALL_HRTF_DATA=OFF \
	-DALSOFT_INSTALL_AMBDEC_PRESETS=OFF

# Apps may only contain libraries as frameworks. Its own name, because the
# system has an OpenAL.framework as well.
FRAMEWORK="$OC_IOS_PREFIX/Frameworks/OpenALSoft.framework"
rm -rf "$FRAMEWORK"
mkdir -p "$FRAMEWORK"
cp -L "$OC_IOS_PREFIX/lib/libopenal.dylib" "$FRAMEWORK/OpenALSoft"
install_name_tool -id @rpath/OpenALSoft.framework/OpenALSoft "$FRAMEWORK/OpenALSoft"
cat > "$FRAMEWORK/Info.plist" <<EOF
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
	<key>CFBundleExecutable</key><string>OpenALSoft</string>
	<key>CFBundleIdentifier</key><string>org.openclonk.openalsoft</string>
	<key>CFBundleInfoDictionaryVersion</key><string>6.0</string>
	<key>CFBundleName</key><string>OpenALSoft</string>
	<key>CFBundlePackageType</key><string>FMWK</string>
	<key>CFBundleShortVersionString</key><string>$OPENAL_VERSION</string>
	<key>CFBundleVersion</key><string>$OPENAL_VERSION</string>
	<key>MinimumOSVersion</key><string>$TARGET</string>
</dict>
</plist>
EOF
codesign --force --sign - "$FRAMEWORK"

echo "=== Libraries for $PLATFORM ($ARCH) are in $OC_IOS_PREFIX"
