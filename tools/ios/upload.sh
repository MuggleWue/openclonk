#!/usr/bin/env bash
# Sign the app and send it to TestFlight. Apple signs with a certificate that it
# keeps itself, so only a key of App Store Connect with the role Admin is needed.
#
#   tools/ios/build.sh device --archive
#   tools/ios/upload.sh
#
# Environment:
#   APPLE_TEAM_ID        team of the developer account
#   APPSTORE_KEY_ID      ID of the key
#   APPSTORE_ISSUER_ID   ID above the list of keys
#   APPSTORE_KEY_P8      content of the .p8 file

set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
ARCHIVE="$ROOT/build/ios/OpenClonk.xcarchive"
for name in APPLE_TEAM_ID APPSTORE_KEY_ID APPSTORE_ISSUER_ID APPSTORE_KEY_P8; do
	if [ -z "${!name:-}" ]; then
		echo "$name is missing" >&2
		exit 1
	fi
done
if [ ! -d "$ARCHIVE" ]; then
	echo "$ARCHIVE is missing. Run tools/ios/build.sh device --archive first." >&2
	exit 1
fi

TEMP="$(mktemp -d)"
trap 'rm -rf "$TEMP"' EXIT
(umask 077 && printf '%s\n' "$APPSTORE_KEY_P8" > "$TEMP/key.p8")
cat > "$TEMP/options.plist" <<EOF
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
	<key>method</key>
	<string>app-store-connect</string>
	<key>destination</key>
	<string>upload</string>
	<key>signingStyle</key>
	<string>automatic</string>
	<key>teamID</key>
	<string>$APPLE_TEAM_ID</string>
	<key>manageAppVersionAndBuildNumber</key>
	<false/>
</dict>
</plist>
EOF
xcodebuild -exportArchive -archivePath "$ARCHIVE" -exportPath "$TEMP/export" \
	-exportOptionsPlist "$TEMP/options.plist" -allowProvisioningUpdates \
	-authenticationKeyPath "$TEMP/key.p8" -authenticationKeyID "$APPSTORE_KEY_ID" \
	-authenticationKeyIssuerID "$APPSTORE_ISSUER_ID"
echo "=== Sent. App Store Connect needs some minutes to process the app."
