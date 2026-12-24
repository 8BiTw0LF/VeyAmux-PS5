#!/usr/bin/env bash
# VeyAmux for PS5 on this PC: builds the title's own code for the PC's Vulkan driver and draws pages without a console.
#   tools/host.sh build
#   tools/host.sh shot OUT.png FRAMES ["press lines"]     e.g. tools/host.sh shot /tmp/a.png 40 "press veyamux 3 r1"
set -euo pipefail
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd); build="$root/build/host"
if [[ ${1:-} == build ]]; then
    [[ -f $build/build.ninja ]] || cmake -S "$root/ps5" -B "$build" -G Ninja -DPS5_HOST_REFERENCE=ON -DCMAKE_BUILD_TYPE=Release > "$root/build/host.log" 2>&1 || { tail -20 "$root/build/host.log"; exit 1; }
    ninja -C "$build" ps5-samples-host
    exit
fi
app="$build/app"; mkdir -p "$app"; ln -sfn "$root/title/assets" "$app/assets"; ln -sfn "$root/shaders" "$app/shaders"; ln -sfn "$root/cores/system" "$app/system"
printf 'frames %s\nscreenshot\nsamples veyamux\n%s\n' "$3" "${4:-}" > "$app/test-run.txt"; rm -f "$app/screenshots/veyamux.ppm"
"$build/ps5-samples-host" > "$build/run.log" 2>&1 || { tail -5 "$build/run.log"; exit 1; }
grep -E "missing|frame generation|rror" "$build/run.log" || true
python3 -c 'import sys; from PIL import Image; Image.open(sys.argv[1]).save(sys.argv[2])' "$app/screenshots/veyamux.ppm" "$2"
