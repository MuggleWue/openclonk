#!/usr/bin/env bash
# Build the OpenClonk app for iPhone and iPad. Needs a Mac with Xcode, CMake,
# Ninja and python3. See docs/ios/README.md.
#
# Usage:
#   tools/ios/build.sh [simulator|device] [--project-only|--archive]
#
#   simulator       app for the simulator (default)
#   device          app for real devices, as an unsigned OpenClonk.ipa, or
#                   signed if OC_IOS_TEAM is set
#   --project-only  prepare everything, but build the app in Xcode
#   --archive       also build/ios/OpenClonk.xcarchive, which tools/ios/upload.sh
#                   signs and sends to TestFlight
#
# Optional environment:
#   OC_IOS_TEAM         Team ID of your Apple developer account, for signing
#   OC_IOS_BUNDLE_ID    identifier of the app (default: io.github.mugglewue.openclonk)
#   OC_IOS_BUILD_NUMBER TestFlight needs a new one for each upload of a version
#                       (default: the version)
#   OC_IOS_ARCH, OC_IOS_DEPLOYMENT_TARGET: see build_dependencies.sh

set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
PLATFORM=simulator
PROJECT_ONLY=
ARCHIVE=
for arg in "$@"; do
	case "$arg" in
		simulator|device) PLATFORM="$arg" ;;
		--project-only) PROJECT_ONLY=1 ;;
		--archive) ARCHIVE=1 ;;
		*) echo "Unknown argument: $arg" >&2; exit 1 ;;
	esac
done
if [ -n "$ARCHIVE" ] && [ "$PLATFORM" != device ]; then
	echo "Only apps for devices can be archived" >&2
	exit 1
fi
ARCH="${OC_IOS_ARCH:-arm64}"
export OC_IOS_DEPLOYMENT_TARGET="${OC_IOS_DEPLOYMENT_TARGET:-16.3}"
OUT="$ROOT/build/ios"
PREFIX="${OC_IOS_PREFIX:-$OUT/prefix-$PLATFORM-$ARCH}"
if [ "$PLATFORM" = device ]; then SDK=iphoneos; else SDK=iphonesimulator; fi

OC_IOS_PREFIX="$PREFIX" "$ROOT/tools/ios/build_dependencies.sh" "$PLATFORM"

echo "=== Host tools and game data"
cmake -G Ninja -S "$ROOT" -B "$OUT/host-tools" -DC4GROUP_TOOL_ONLY=ON -DCMAKE_BUILD_TYPE=RelWithDebInfo -DENABLE_LTO=OFF
cmake --build "$OUT/host-tools" --target c4group oc-licenses-into-code
python3 "$ROOT/tools/android/pack_game_data.py" --c4group "$OUT/host-tools/c4group" --directory "$OUT/data/game"

echo "=== Xcode project"
SIGNING=(-DCMAKE_XCODE_ATTRIBUTE_CODE_SIGN_STYLE=Automatic)
if [ -n "${OC_IOS_TEAM:-}" ]; then
	SIGNING+=(-DCMAKE_XCODE_ATTRIBUTE_DEVELOPMENT_TEAM="$OC_IOS_TEAM")
fi
cmake -G Xcode -S "$ROOT" -B "$OUT/$PLATFORM" \
	-DCMAKE_SYSTEM_NAME=iOS \
	-DCMAKE_OSX_SYSROOT="$SDK" \
	-DCMAKE_OSX_ARCHITECTURES="$ARCH" \
	-DCMAKE_OSX_DEPLOYMENT_TARGET="$OC_IOS_DEPLOYMENT_TARGET" \
	-DCMAKE_PREFIX_PATH="$PREFIX" \
	-DCMAKE_FRAMEWORK_PATH="$PREFIX/Frameworks" \
	-DCMAKE_FIND_ROOT_PATH="$PREFIX;$(xcrun --sdk "$SDK" --show-sdk-path)" \
	-DCMAKE_FIND_ROOT_PATH_MODE_LIBRARY=ONLY \
	-DCMAKE_FIND_ROOT_PATH_MODE_INCLUDE=ONLY \
	-DCMAKE_FIND_ROOT_PATH_MODE_PACKAGE=ONLY \
	-DAudio_TK=OpenAL \
	-DCMAKE_XCODE_ATTRIBUTE_GCC_WARN_64_TO_32_BIT_CONVERSION=NO \
	-DIMPORT_NATIVE_TOOLS="$OUT/host-tools/NativeToolsExport.cmake" \
	-DOC_IOS_GAME_DATA="$OUT/data/game" \
	-DOC_IOS_BUNDLE_ID="${OC_IOS_BUNDLE_ID:-io.github.mugglewue.openclonk}" \
	-DOC_IOS_BUILD_NUMBER="${OC_IOS_BUILD_NUMBER:-}" \
	"${SIGNING[@]}"
if [ -n "$PROJECT_ONLY" ]; then
	echo "=== Open $OUT/$PLATFORM/openclonk.xcodeproj in Xcode"
	exit 0
fi

echo "=== App"
XCODE_ARGS=(-project "$OUT/$PLATFORM/openclonk.xcodeproj" -scheme openclonk -configuration RelWithDebInfo
	-sdk "$SDK" -destination "generic/platform=$([ "$PLATFORM" = device ] && echo iOS || echo 'iOS Simulator')"
	-derivedDataPath "$OUT/$PLATFORM/DerivedData" ONLY_ACTIVE_ARCH=NO)
if [ "$PLATFORM" = simulator ]; then
	XCODE_ARGS+=(CODE_SIGN_IDENTITY=-)
elif [ -n "${OC_IOS_TEAM:-}" ]; then
	XCODE_ARGS+=(-allowProvisioningUpdates)
else
	XCODE_ARGS+=(CODE_SIGNING_ALLOWED=NO)
fi
xcodebuild "${XCODE_ARGS[@]}" -quiet build

APP="$OUT/$PLATFORM/RelWithDebInfo-$SDK/OpenClonk.app"
for file in game/System.ocg game/Music.ocg de.lproj/InfoPlist.strings Frameworks/OpenALSoft.framework; do
	if [ ! -e "$APP/$file" ]; then
		echo "$file is missing in $APP:" >&2
		ls -R "$APP" | head -60 >&2
		exit 1
	fi
done
# App Store Connect refuses apps with these classes if Info.plist does not say what they are for
for binary in "$APP/OpenClonk" "$APP/Frameworks/OpenALSoft.framework/OpenALSoft"; do
	if nm -u "$binary" | grep -E '_OBJC_CLASS_\$_(AVCapture|CBCentralManager|CBPeripheralManager|CLLocationManager|CMMotionManager|PHPhotoLibrary)'; then
		echo "$binary uses protected functions of the system" >&2
		exit 1
	fi
	# Info.plist tells Apple that the app contains no encryption of its own (docs/ios/README.md)
	if nm "$binary" | grep -E ' [TtSs] _(SSL_CTX_new|EVP_[A-Z][A-Za-z]+Init(_ex)?|AES_(set_)?encrypt(_key)?|mbedtls_ssl_init|wolfSSL_new|gnutls_init)$' ||
		grep -aoE 'OpenSSL [0-9]+\.[0-9]+\.[0-9]+' "$binary"; then
		echo "$binary contains an encryption library" >&2
		exit 1
	fi
done
if [ "$PLATFORM" = device ]; then
	rm -rf "$OUT/ipa" "$OUT/OpenClonk.ipa"
	mkdir -p "$OUT/ipa/Payload"
	cp -R "$APP" "$OUT/ipa/Payload/"
	(cd "$OUT/ipa" && zip -qry "$OUT/OpenClonk.ipa" Payload)
	rm -rf "$OUT/ipa"
	echo "=== $OUT/OpenClonk.ipa"
	if [ -n "$ARCHIVE" ]; then
		# Put together from the app built above, instead of building it again with "xcodebuild archive"
		XCARCHIVE="$OUT/OpenClonk.xcarchive"
		rm -rf "$XCARCHIVE"
		mkdir -p "$XCARCHIVE/Products/Applications" "$XCARCHIVE/dSYMs"
		cp -R "$APP" "$XCARCHIVE/Products/Applications/"
		if [ -d "$APP.dSYM" ]; then cp -R "$APP.dSYM" "$XCARCHIVE/dSYMs/"; fi
		python3 "$ROOT/tools/ios/archive_info.py" "$XCARCHIVE" OpenClonk.app
		echo "=== $XCARCHIVE"
	fi
else
	echo "=== $APP"
fi
