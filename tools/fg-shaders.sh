#!/usr/bin/env bash
# VeyAmux's own frame generation for games: framegen/veyamux/*.hlsl -> SPIR-V (shaders/glsl/veyamux/fg-*.spv, for VeyAmux itself) and PS5 code (framegen/veyamux/built/, for games).
# The built files are in the repository, so nobody else needs this. It takes
#   DXC   Microsoft's shader compiler (VeyAmux for Linux: scripts/fetch-tools.sh)
#   NGSC  FGNG's tools/ngsc.c, built with opengnm-psbc a92a1228 and the patch of ps5-opengl (sha256 790d9e2e...): see docs/PLAN.md
set -euo pipefail
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd); in=$root/framegen/veyamux; out=$in/built; spv=$root/shaders/glsl/veyamux; mkdir -p "$out"
for s in luma flow fill select still held cut between panel; do
    LD_LIBRARY_PATH=$(dirname "${DXC:?}")/../lib "$DXC" -spirv -T cs_6_0 -E main -O3 -fspv-target-env=vulkan1.1 "$in/$s.hlsl" -Fo "$spv/fg-$s.spv"
    said=$("${NGSC:?}" "$spv/fg-$s.spv" "$out/$s.ngs" 2>&1) || { echo "$s: $said"; exit 1; }
    if grep -qi "unsupported" <<< "$said"; then echo "$s: $said"; exit 1; fi
done
# for PS4 games: the same ones for the older chip (NGSC4: see crt-shaders.sh), and what makes a picture as large as the screen
LD_LIBRARY_PATH=$(dirname "$DXC")/../lib "$DXC" -spirv -T cs_6_0 -E main -O3 -fspv-target-env=vulkan1.1 "$in/enlarge.hlsl" -Fo "$spv/fg-enlarge.spv"; mkdir -p "$out/ps4"
for s in luma flow fill select still held cut between enlarge panel; do said=$(PS4=1 "${NGSC4:?}" "$spv/fg-$s.spv" "$out/ps4/$s.ngs" 2>&1) || { echo "$s: $said"; exit 1; }; if grep -qi "unsupported" <<< "$said"; then echo "$s: $said"; exit 1; fi; done
# what only VeyAmux itself runs, on the title's Vulkan: a finer first step, and the last step with MihawkGen's network beside it
for x in "luma FINE luma" "between NETWORK mixed" "doubt NETWORK doubt" "guard NETWORK guard" "calm NETWORK calm"; do read -r s d to <<< "$x"; LD_LIBRARY_PATH=$(dirname "$DXC")/../lib "$DXC" -spirv -T cs_6_0 -E main -O3 -fspv-target-env=vulkan1.1 -D "$d" "$in/$s.hlsl" -Fo "$spv/fg-$s-$d.tmp"; mv "$spv/fg-$s-$d.tmp" "$spv/fg-$to.spv"; done
ls -l "$out"
