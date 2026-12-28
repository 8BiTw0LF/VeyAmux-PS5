#!/usr/bin/env bash
# The old screens: framegen/crt/*.hlsl -> SPIR-V (shaders/glsl/veyamux/crt-*.spv, for VeyAmux itself) and PS5 code (framegen/crt/built/, for games).
# The built files are in the repository. DXC and NGSC: see fg-shaders.sh.
set -euo pipefail
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd); in=$root/framegen/crt; out=$in/built; spv=$root/shaders/glsl/veyamux; mkdir -p "$out"
for s in shrink geom lottes easymode zfast lcd; do
    LD_LIBRARY_PATH=$(dirname "${DXC:?}")/../lib "$DXC" -spirv -T cs_6_0 -E main -O3 -fspv-target-env=vulkan1.1 "$in/$s.hlsl" -Fo "$spv/crt-$s.spv"
    said=$("${NGSC:?}" "$spv/crt-$s.spv" "$out/$s.ngs" 2>&1) || { echo "$s: $said"; exit 1; }
    if grep -qi "unsupported" <<< "$said"; then echo "$s: $said"; exit 1; fi
    echo "$s: $(wc -c < "$out/$s.ngs") bytes"
done
