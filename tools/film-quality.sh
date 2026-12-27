#!/usr/bin/env bash
set -euo pipefail
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd); work=${FG_BUILD:-$(mktemp -d)}; volk=$root/ps5/third_party/volk; how=(-O2 -w -DVK_NO_PROTOTYPES -include "$volk/volk.h" -I"$volk" -I"$root/base" -I"$root/framegen/include" -I"$root/external" -I"$root/external/tinygltf" -I"$root/external/glm" -I"$root/external/ktx/include")
if [[ ! -f $work/q ]]; then
    gcc -O2 -c "$root/framegen/veyamux/plan.c" -o "$work/plan.o"; gcc "${how[@]}" -c "$volk/volk.c" -o "$work/volk.o"
    g++ -std=c++20 "${how[@]}" "$root/tools/film-quality.cpp" "$root"/app/{between,gpu}.cpp "$root"/framegen/src/*.cpp "$root"/base/Vulkan{Device,Buffer,Tools}.cpp "$work"/{plan,volk}.o -ldl -o "$work/q"
fi
"$work/q" "$root" "$@"
