#!/usr/bin/env bash
# Makes the release: build/VCPDFR-<version>.zip, and beside it VCLS-<version>-source.zip (the GPL's: VCLS.dll is in the zip).
#   INSTALL.txt                  how to install by hand
#   install.bat, install.ps1     does the same, for who wants it (tools/installer)
#   mods/                        everything that goes in the game's mods folder, as it goes there:
#     VCPDFR.asi, vcpdfr/cards/ (licence and plates), vcpdfr/lang/, vcpdfr/plugins/VCLS.dll
#   sdk/, README.md, LICENSE, licenses/
# ViceHook isn't in it: people get the newest from its own page.
# usage: tools/package.sh <VCPDFR.asi> <the VCLS folder, built and committed>
set -euo pipefail
ASI=$(realpath "${1:-build/VCPDFR.asi}"); cd "$(dirname "$0")/.."; VCLS=${2:-../VCLS}
VERSION=$(sed -n 's/^#define MOD_VERSION "\(.*\)"/\1/p' src/core.h)
OUT=build/package; rm -rf "$OUT"; mkdir -p "$OUT/mods/vcpdfr/plugins" "$OUT/mods/vcpdfr/lang" "$OUT/sdk/lpdfr" "$OUT/sdk/vicehook" "$OUT/licenses"
cp "$ASI" "$OUT/mods/VCPDFR.asi"
cp -r assets/cards "$OUT/mods/vcpdfr/cards"
cp "$VCLS/build/VCLS.dll" "$OUT/mods/vcpdfr/plugins/"
for tr in lang/*.tsv; do case "$tr" in */template.tsv) ;; *) cp "$tr" "$OUT/mods/vcpdfr/lang/" ;; esac; done
cp tools/installer/INSTALL.txt tools/installer/install.ps1 tools/installer/install.bat README.md LICENSE "$OUT/"
cp licenses/* "$OUT/licenses/"
cp -r sdk/lpdfr/. docs/SDK.md "$OUT/sdk/lpdfr/"; rm -rf "$OUT"/sdk/lpdfr/examples/*/build
cp -r sdk/vicehook/inc sdk/vicehook/ViceHook.def sdk/vicehook/LICENSE sdk/vicehook/NOTICE.md "$OUT/sdk/vicehook/"
# No personal details from the PC it was built on.
if grep -rlaiE 'C:.Users.[a-z]+|vcpdfr\.ini\.bak' "$OUT/mods" | grep .; then echo "a path from this PC is in there"; exit 1; fi
# (Python's zipfile: forward slashes in the paths, which every unzip tool takes.)
python - "$OUT" "build/VCPDFR-$VERSION.zip" <<'PYZIP'
import os, sys, zipfile
src, dst = sys.argv[1:]
with zipfile.ZipFile(dst, "w", zipfile.ZIP_DEFLATED) as z:
    for root, _, files in os.walk(src):
        for f in sorted(files):
            full = os.path.join(root, f)
            z.write(full, os.path.relpath(full, src).replace(os.sep, "/"))
print(dst, round(os.path.getsize(dst) / 1e6, 1), "MB")
PYZIP
git -C "$VCLS" archive --format=zip --prefix=VCLS/ -o "$PWD/build/VCLS-$VERSION-source.zip" HEAD
(cd build && sha256sum "VCPDFR-$VERSION.zip" "VCLS-$VERSION-source.zip")
