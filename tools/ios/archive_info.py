#!/usr/bin/env python3
"""Write the Info.plist of an .xcarchive, which Xcode needs to export the app.

  tools/ios/archive_info.py build/ios/OpenClonk.xcarchive OpenClonk.app
"""
import plistlib
import sys
from datetime import datetime, timezone
from pathlib import Path


def main():
    archive, app = Path(sys.argv[1]), sys.argv[2]
    info = plistlib.loads((archive / "Products/Applications" / app / "Info.plist").read_bytes())
    archive_info = {
        "ArchiveVersion": 2,
        "CreationDate": datetime.now(timezone.utc).replace(tzinfo=None),
        "Name": info["CFBundleName"],
        "SchemeName": info["CFBundleName"],
        "ApplicationProperties": {
            "ApplicationPath": f"Applications/{app}",
            "Architectures": ["arm64"],
            "CFBundleIdentifier": info["CFBundleIdentifier"],
            "CFBundleShortVersionString": info["CFBundleShortVersionString"],
            "CFBundleVersion": info["CFBundleVersion"],
            "SigningIdentity": "",
        },
    }
    (archive / "Info.plist").write_bytes(plistlib.dumps(archive_info))
    print(f"{info['CFBundleIdentifier']} {info['CFBundleShortVersionString']} ({info['CFBundleVersion']})")


if __name__ == "__main__":
    main()
