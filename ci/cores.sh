#!/usr/bin/env bash
# The cores for a package: ci/cores.sh FOLDER -> FOLDER/{cores,system}. They take hours to build and change seldom, so they come
# from an earlier package (cores/prebuilt.txt) while what they are made from is the same; else they are built here.
set -euo pipefail
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd); out=${1:?folder}; mkdir -p "$out"; out=$(cd "$out" && pwd)
read -r key sha url < <(grep -v '^#' "$root/cores/prebuilt.txt")
if [[ $("$root/ci/cores-key.sh") == "$key" ]]; then
    work=$(mktemp -d); trap 'rm -r "$work"' EXIT
    curl -fsSL --retry 3 -o "$work/p.zip" "$url"; echo "$sha  $work/p.zip" | sha256sum -c --quiet
    unzip -q "$work/p.zip" 'PPSA99271/cores/*' 'PPSA99271/system/*' -d "$work"; mv "$work/PPSA99271/cores" "$work/PPSA99271/system" "$out/"
else
    [[ -d $root/../cores/info ]] || git clone -q --depth 1 https://github.com/libretro/libretro-core-info "$root/../cores/info"
    "$root/cores/build.sh" all; python3 "$root/cores/stage.py" "$out"
fi
ls "$out/cores" | grep -c '_libretro.so$'
