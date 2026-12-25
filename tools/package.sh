#!/usr/bin/env bash
# dist/PPSA99271 and the helper in one ZIP: tools/package.sh -> dist/VeyAmux-PS5-<version>.zip
#   tools/package.sh test      a test version: its name has the time it was made too
#   VEYAMUX_CORES=<folder>     cores and system files made ready before (ci/cores.sh)
set -euo pipefail
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd); cd "$root/dist"; version=$(sed -n 's/^#define VEYAMUX_VERSION "\(.*\)"/\1/p' "$root/app/app.h")
[[ -f PPSA99271/eboot.bin && -f veyamuxd.elf ]] || { echo "build the title and the helper first" >&2; exit 1; }
if [[ -n ${VEYAMUX_CORES:-} ]]; then rm -rf PPSA99271/cores PPSA99271/system; cp -r "$VEYAMUX_CORES/cores" "$VEYAMUX_CORES/system" PPSA99271/; else python3 "$root/cores/stage.py" "$root/dist/PPSA99271"; fi
cp veyamuxd.elf PPSA99271/veyamuxd.elf; cp "$root/VeyAmux-Installer.elf" PPSA99271/VeyAmux-Installer.elf; cp "$root/LICENSE" PPSA99271/LICENSE; made=$(date +%s); echo "$version $made${1:+ $1}" > PPSA99271/version.txt   # (the installer goes by it)
cp "$root/docs/FOERSTE-TEST.md" "$root/docs/CORES.md" .
name=VeyAmux-PS5-$version.zip; [[ ${1:-} != test ]] || name=VeyAmux-PS5-$version-$made.zip
rm -f VeyAmux-PS5-*.zip; zip -qr9 "$name" PPSA99271 FOERSTE-TEST.md CORES.md; rm FOERSTE-TEST.md CORES.md; ls -l "$name"
