#!/usr/bin/env bash
# The old screens: framegen/crt/*.hlsl -> SPIR-V (shaders/glsl/veyamux/crt-*.spv, for VeyAmux itself) PS5 code (framegen/crt/built/, for games)
# and PS4 code (framegen/crt/built/ps4/, for PS4 games). The built files are in the repository. DXC and NGSC: see fg-shaders.sh.
# NGSC4: the same ngsc with tools/ps4-shaders.patch, which lets PS4=1 name the older chip and gives the compiler that chip's true number of registers.
set -euo pipefail
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd); in=$root/framegen/crt; out=$in/built; spv=$root/shaders/glsl/veyamux; mkdir -p "$out"
for s in shrink geom lottes easymode zfast lcd; do
    LD_LIBRARY_PATH=$(dirname "${DXC:?}")/../lib "$DXC" -spirv -T cs_6_0 -E main -O3 -fspv-target-env=vulkan1.1 "$in/$s.hlsl" -Fo "$spv/crt-$s.spv"
    said=$("${NGSC:?}" "$spv/crt-$s.spv" "$out/$s.ngs" 2>&1) || { echo "$s: $said"; exit 1; }
    if grep -qi "unsupported" <<< "$said"; then echo "$s: $said"; exit 1; fi
    mkdir -p "$out/ps4"; PS4=1 "${NGSC4:?}" "$spv/crt-$s.spv" "$out/ps4/$s.ngs"
    echo "$s: $(wc -c < "$out/$s.ngs") and $(wc -c < "$out/ps4/$s.ngs") bytes"
done
