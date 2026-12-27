#!/usr/bin/env bash
# Brings Abyssal Garden over from VeyAmux for Linux: tools/abyssal.sh <VeyAmux for Linux>. The world, its sound and its shaders are that version's, unchanged;
# only the renderer's file is adapted (app/abyssal/AbyssalScene.cpp). The result is in the repository, so nobody else needs this. Takes cargo.
set -euo pipefail
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd); from=${1:?the folder of VeyAmux for Linux}/src/abyssal; to=$root/app/abyssal
cp "$from"/AbyssalMath.{h,cpp} "$from"/AbyssalWorld.{h,cpp} "$from"/AbyssalAudio.{h,cpp} "$to/"
cargo build --release --locked --manifest-path "$root/tools/abyssal/Cargo.toml" --target-dir "$root/build/abyssal"
"$root/build/abyssal/release/abyssal-spirv" "$from/wgsl" "$root/shaders/glsl/veyamux/abyssal-"; mv "$root/shaders/glsl/veyamux/abyssal-shaders.inc" "$to/shaders.inc"
