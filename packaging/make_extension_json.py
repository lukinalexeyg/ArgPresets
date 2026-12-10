#!/usr/bin/env python3
"""Write an extension-registry entry from built plugin metadata and .7z archives.

The registry file is valid only after the GitHub release exists and the hashes
match the published archives. Copy the result into a fork of
https://github.com/qt-creator/extension-registry at
registry/lukinalexeyg.argpresets/extension.json

metadata["Version"] is the plugin version (ARGPRESETS_VERSION), not the
Qt Creator version the binary was built against. Assets are named
ArgPresets-<Version>-<platform>.7z and published on the git tag v<Version>.
"""

import argparse
import hashlib
import json
import sys
from pathlib import Path

REPO = "lukinalexeyg/ArgPresets"
PLATFORMS = (
    ("Windows-x64", "Windows", "x86_64"),
    ("Windows-arm64", "Windows", "arm64"),
    ("Linux-x64", "Linux", "x86_64"),
    ("Linux-arm64", "Linux", "arm64"),
    ("macOS-universal", "macOS", "x86_64"),
    ("macOS-universal", "macOS", "arm64"),
)


def sha256(path):
    digest = hashlib.sha256()
    with path.open("rb") as handle:
        for chunk in iter(lambda: handle.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--metadata",
        type=Path,
        required=True,
        help="Generated ArgPresets.json (build/src/ArgPresets.json)",
    )
    parser.add_argument(
        "--archives",
        type=Path,
        required=True,
        help="Directory that contains the release .7z files",
    )
    parser.add_argument("--repo", default=REPO, help="GitHub owner/name")
    parser.add_argument(
        "--output",
        type=Path,
        default=Path("packaging/out/lukinalexeyg.argpresets/extension.json"),
    )
    args = parser.parse_args()

    metadata = json.loads(args.metadata.read_text(encoding="utf-8"))
    version = metadata["Version"]
    sources = []
    missing = []
    seen = set()
    for artifact, platform, arch in PLATFORMS:
        filename = "ArgPresets-%s-%s.7z" % (version, artifact)
        path = args.archives / filename
        if not path.is_file():
            if filename not in seen:
                missing.append(filename)
            seen.add(filename)
            continue
        sources.append(
            {
                "url": "https://github.com/%s/releases/download/v%s/%s"
                % (args.repo, version, filename),
                "sha256": sha256(path),
                "platform": {"name": platform, "architecture": arch},
            }
        )

    if not sources:
        print("No archives found in %s" % args.archives, file=sys.stderr)
        for name in missing:
            print("  missing %s" % name, file=sys.stderr)
        return 1
    for name in missing:
        print("warning: skipped missing %s" % name, file=sys.stderr)

    document = {
        "$schema": "../../schema/extension.schema.json",
        "info": {
            "id": metadata["Id"],
            "vendor_id": metadata["VendorId"],
            "display_name": metadata["Name"],
            "display_vendor": metadata["Vendor"],
            "license": "open-source",
        },
        "latest": version,
        "versions": {version: {"sources": sources, "metadata": metadata}},
    }

    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(
        json.dumps(document, indent=4, ensure_ascii=False) + "\n", encoding="utf-8"
    )
    print(args.output)
    return 0


if __name__ == "__main__":
    sys.exit(main())
