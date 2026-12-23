#!/usr/bin/env bash
# Build the OpenClonk app for SailfishOS (64-bit ARM, 5.1 or newer) as an RPM
# package on Linux. See docs/sailfishos/README.md.
#
# Usage:
#   tools/sailfishos/build.sh
#
# Optional environment:
#   OC_SAILFISH_PREFIX  the libraries of build_dependencies.sh; built if they are
#                       missing (default: build/sailfishos/prefix)
#   OC_SAILFISH_BUILD   build directory (default: build/sailfishos)
#
# Needed on Ubuntu 24.04: rpm and the packages listed in build_dependencies.sh

set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
OUT="${OC_SAILFISH_BUILD:-$ROOT/build/sailfishos}"
export OC_SAILFISH_PREFIX="${OC_SAILFISH_PREFIX:-$OUT/prefix}"
APP=harbour-openclonk
mkdir -p "$OUT"

OC_DEPS_WORK="${OC_DEPS_WORK:-$OUT/deps}" "$ROOT/tools/sailfishos/build_dependencies.sh"

echo "=== Host tools and game data"
cmake -G Ninja -S "$ROOT" -B "$OUT/host-tools" -DC4GROUP_TOOL_ONLY=ON -DCMAKE_BUILD_TYPE=RelWithDebInfo -DENABLE_LTO=OFF
cmake --build "$OUT/host-tools" --target c4group oc-licenses-into-code
python3 "$ROOT/tools/android/pack_game_data.py" --c4group "$OUT/host-tools/c4group" --directory "$OUT/game-data"

echo "=== App"
# Without this, libraries of this computer would be found
export PKG_CONFIG_LIBDIR="$OC_SAILFISH_PREFIX/lib/pkgconfig"
cmake -G Ninja -S "$ROOT" -B "$OUT/app" \
	-DCMAKE_TOOLCHAIN_FILE="$ROOT/tools/sailfishos/toolchain.cmake" \
	-DOC_PLATFORM_SAILFISH=ON \
	-DCMAKE_BUILD_TYPE=RelWithDebInfo \
	-DCMAKE_PREFIX_PATH="$OC_SAILFISH_PREFIX" \
	-DCMAKE_FIND_ROOT_PATH="$OC_SAILFISH_PREFIX" \
	-DCMAKE_INSTALL_RPATH="/usr/share/$APP/lib" \
	-DCMAKE_BUILD_WITH_INSTALL_RPATH=ON \
	-DOPENSSL_USE_STATIC_LIBS=ON \
	-DAudio_TK=OpenAL \
	-DIMPORT_NATIVE_TOOLS="$OUT/host-tools/NativeToolsExport.cmake"
cmake --build "$OUT/app" --target openclonk

echo "=== Package"
PAYLOAD="$OUT/payload"
SHARE="$PAYLOAD/usr/share/$APP"
rm -rf "$PAYLOAD" "$OUT/rpm"
mkdir -p "$PAYLOAD/usr/bin" "$PAYLOAD/usr/share/applications" "$SHARE/lib"
aarch64-linux-gnu-strip -o "$PAYLOAD/usr/bin/$APP" "$OUT/app/openclonk"
aarch64-linux-gnu-strip -o "$SHARE/lib/libopenal.so.1" "$OC_SAILFISH_PREFIX/lib/libopenal.so.1"
cp -R "$OUT/game-data" "$SHARE/game"
cp "$ROOT/COPYING" "$ROOT/TRADEMARK" "$SHARE/"
cp "$ROOT/licenses/LGPL.txt" "$SHARE/lib/libopenal-LICENSE.txt"
cp "$ROOT/packaging/sailfishos/$APP.desktop" "$PAYLOAD/usr/share/applications/"
for size in 86x86 108x108 128x128 172x172; do
	install -Dm 644 "$ROOT/packaging/icons/sailfishos/$size/openclonk.png" \
		"$PAYLOAD/usr/share/icons/hicolor/$size/apps/$APP.png"
done
chmod -R u=rwX,go=rX "$PAYLOAD"

# A newer C library than the one of SailfishOS 5.1 must not be needed
newest_glibc=$(aarch64-linux-gnu-objdump -T "$PAYLOAD/usr/bin/$APP" "$SHARE/lib/libopenal.so.1" | grep -o 'GLIBC_[0-9.]*' | sort -Vu | tail -1)
if [ "$(printf '%s\nGLIBC_2.41\n' "$newest_glibc" | sort -V | tail -1)" != GLIBC_2.41 ]; then
	echo "The app needs $newest_glibc, but SailfishOS 5.1 has only GLIBC_2.41" >&2
	exit 1
fi

VERSION=$(sed -n 's/^#define C4RELEASE "\(.*\)"$/\1/p' "$OUT/app/C4Version.h")
rpmbuild -bb --quiet --target aarch64-linux \
	--define "_topdir $OUT/rpm" --define "_rpmdir $OUT" --define "_rpmfilename %{name}-%{version}-%{release}.%{arch}.rpm" \
	--define "app_version $VERSION" --define "payload $PAYLOAD" \
	"$ROOT/packaging/sailfishos/$APP.spec"
echo "=== $OUT/$APP-$VERSION-1.aarch64.rpm"
