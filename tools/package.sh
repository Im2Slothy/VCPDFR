#!/usr/bin/env bash
# Makes the release: build/VCPDFR-<version>.zip, and beside it VCLS-<version>-source.zip (the GPL's: VCLS.dll is in the zip).
#   INSTALL.txt                  how to install by hand
#   install.bat, install.ps1     does the same, for who wants it (tools/installer)
#   mods/                        everything that goes in the game's mods folder, as it goes there:
#     VCPDFR.asi, vcpdfr/cards/ (licence and plates), vcpdfr/lang/, vcpdfr/plugins/VCLS.dll
#   sdk/, README.md, LICENSE, licenses/
# And OneClick-VCPDFR-<version>.zip, for launchers that install a mod by themselves (Americas Launcher's Mods page): only mods/, README.md,
# LICENSE and licenses/. They take no scripts and no .tsv, so the languages are .txt in there (the mod reads both).
# ViceHook isn't in it: people get the newest from its own page.
# usage: tools/package.sh <VCPDFR.asi> <the VCLS folder, built and committed>
set -euo pipefail
ASI=$(realpath "${1:-build/VCPDFR.asi}"); cd "$(dirname "$0")/.."; VCLS=${2:-../VCLS}
VERSION=$(sed -n 's/^#define MOD_VERSION "\(.*\)"/\1/p' src/core.h)
OUT=build/package; rm -rf "$OUT"; mkdir -p "$OUT/mods/vcpdfr/plugins" "$OUT/mods/vcpdfr/lang" "$OUT/sdk/vcpdfr" "$OUT/sdk/vicehook" "$OUT/licenses"
cp "$ASI" "$OUT/mods/VCPDFR.asi"
cp -r assets/cards "$OUT/mods/vcpdfr/cards"
cp "$VCLS/build/VCLS.dll" "$OUT/mods/vcpdfr/plugins/"
for tr in lang/*.tsv; do case "$tr" in */template.tsv) ;; *) cp "$tr" "$OUT/mods/vcpdfr/lang/" ;; esac; done
cp tools/installer/INSTALL.txt tools/installer/install.ps1 tools/installer/install.bat README.md LICENSE "$OUT/"
cp licenses/* "$OUT/licenses/"
cp -r sdk/vcpdfr/. docs/SDK.md docs/CALLOUTS.md "$OUT/sdk/vcpdfr/"; rm -rf "$OUT/sdk/vcpdfr/build"
# (Its links, for somebody who reads it in the zip.)
sed -i "s|](../sdk/vcpdfr/|](|g; s|](examples/|](https://github.com/Im2Slothy/VCPDFR/blob/main/docs/examples/|g; s|](wiki/|](https://github.com/Im2Slothy/VCPDFR/blob/main/docs/wiki/|g" "$OUT/sdk/vcpdfr/SDK.md" "$OUT/sdk/vcpdfr/CALLOUTS.md"
cp -r sdk/vicehook/inc sdk/vicehook/ViceHook.def sdk/vicehook/LICENSE sdk/vicehook/NOTICE.md "$OUT/sdk/vicehook/"
# No personal details from the PC it was built on.
if grep -rlaiE 'C:.Users.[a-z]+|vcpdfr\.ini\.bak' "$OUT/mods" | grep .; then echo "a path from this PC is in there"; exit 1; fi
ONE=build/oneclick; rm -rf "$ONE"; mkdir -p "$ONE"; cp -r "$OUT/mods" "$OUT/README.md" "$OUT/LICENSE" "$OUT/licenses" "$ONE/"
for tr in "$ONE"/mods/vcpdfr/lang/*.tsv; do mv "$tr" "${tr%.tsv}.txt"; done
if find "$ONE/mods" -type f | grep -vE '\.(dll|asi|luau|ini|json|toml|cfg|txt|png|dds|wav)$'; then echo "the one-click installers don't take these"; exit 1; fi
[ "$(find "$ONE" -type f | wc -l)" -le 256 ] || { echo "more than 256 files: too many for the one-click installers"; exit 1; }
# (Python's zipfile: forward slashes in the paths, which every unzip tool takes.)
for z in "$OUT build/VCPDFR-$VERSION.zip" "$ONE build/OneClick-VCPDFR-$VERSION.zip"; do python - $z <<'PYZIP'
import os, sys, zipfile
src, dst = sys.argv[1:]
with zipfile.ZipFile(dst, "w", zipfile.ZIP_DEFLATED) as z:
    for root, _, files in os.walk(src):
        for f in sorted(files):
            full = os.path.join(root, f)
            z.write(full, os.path.relpath(full, src).replace(os.sep, "/"))
print(dst, round(os.path.getsize(dst) / 1e6, 1), "MB")
PYZIP
done
git -C "$VCLS" archive --format=zip --prefix=VCLS/ -o "$PWD/build/VCLS-$VERSION-source.zip" HEAD
(cd build && sha256sum "VCPDFR-$VERSION.zip" "OneClick-VCPDFR-$VERSION.zip" "VCLS-$VERSION-source.zip")
