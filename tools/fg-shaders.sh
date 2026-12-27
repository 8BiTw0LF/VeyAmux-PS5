#!/usr/bin/env bash
# VeyAmux's own frame generation for games: framegen/veyamux/*.hlsl -> SPIR-V (for the test on a PC) and PS5 code (framegen/veyamux/built/).
# The built files are in the repository, so nobody else needs this. It takes
#   DXC   Microsoft's shader compiler (VeyAmux for Linux: scripts/fetch-tools.sh)
#   NGSC  FGNG's tools/ngsc.c, built with opengnm-psbc a92a1228 and the patch of ps5-opengl (sha256 790d9e2e...): see docs/PLAN.md
set -euo pipefail
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd); in=$root/framegen/veyamux; out=$in/built; mkdir -p "$out"
for s in luma flow fill select still cut between; do
    LD_LIBRARY_PATH=$(dirname "${DXC:?}")/../lib "$DXC" -spirv -T cs_6_0 -E main -O3 -fspv-target-env=vulkan1.1 "$in/$s.hlsl" -Fo "$out/$s.spv"
    said=$("${NGSC:?}" "$out/$s.spv" "$out/$s.ngs" 2>&1) || { echo "$s: $said"; exit 1; }
    if grep -qi "unsupported" <<< "$said"; then echo "$s: $said"; exit 1; fi
done
ls -l "$out"
