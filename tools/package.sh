#!/usr/bin/env bash
# dist/PPSA99271 and the helper in one ZIP: tools/package.sh -> dist/VeyAmux-PS5-<version>.zip
set -euo pipefail
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd); cd "$root/dist"; version=$(sed -n 's/^#define VEYAMUX_VERSION "\(.*\)"/\1/p' "$root/app/app.h")
[[ -f PPSA99271/eboot.bin && -f veyamuxd.elf ]] || { echo "build the title and the helper first" >&2; exit 1; }
python3 "$root/cores/stage.py" "$root/dist/PPSA99271"; cp veyamuxd.elf PPSA99271/veyamuxd.elf; cp "$root/VeyAmux-Installer.elf" PPSA99271/VeyAmux-Installer.elf; cp "$root/LICENSE" PPSA99271/LICENSE; echo "$version $(date +%s)" > PPSA99271/version.txt   # (the installer goes by it)
cp "$root/docs/FOERSTE-TEST.md" "$root/docs/CORES.md" .
rm -f "VeyAmux-PS5-$version.zip"; zip -qr9 "VeyAmux-PS5-$version.zip" PPSA99271 FOERSTE-TEST.md CORES.md; rm FOERSTE-TEST.md CORES.md; ls -l "VeyAmux-PS5-$version.zip"
