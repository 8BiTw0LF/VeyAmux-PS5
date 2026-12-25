#!/usr/bin/env bash
# Everything the PS5 build needs beside this repository, at the revisions it is tested with: ci/tools.sh. Run once; GitHub keeps it.
set -euo pipefail
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd); parent=$(dirname "$root")
vulkan=7f492b4c6f67a4e8c8c67a4272cfeef22abea9cc     # mihawk-99/PS5_Vulkan
fork=88d6e41                                         # mihawk-99/PS5_PayloadSDK (its two pins are in its history)
sdk=dfcd88c5b30c6afd60a8ee771e46fef23e6a6aa0        # ps5-payload-dev/sdk, for the helper and the installer: it knows firmware 14.42
get() { [[ -d $parent/$1/.git ]] || git clone -q --filter=blob:none "$2" "$parent/$1"; [[ -z ${3:-} ]] || git -C "$parent/$1" checkout -q "$3"; }
get PS5_Vulkan https://github.com/mihawk-99/PS5_Vulkan.git "$vulkan"
get PS5_PayloadSDK https://github.com/mihawk-99/PS5_PayloadSDK.git "$fork"
get sdk-src https://github.com/ps5-payload-dev/sdk.git "$sdk"
[[ -x $parent/sdk-inst/bin/prospero-clang ]] || make -C "$parent/sdk-src" DESTDIR="$parent/sdk-inst" install > /dev/null
v=$parent/PS5_Vulkan
if [[ ! -f $v/.deps/native/radv-release/PROVENANCE.txt ]]; then
    z=$v/.deps/native/zlib/zlib-1.3.2.tar.gz; mkdir -p "$(dirname "$z")"      # (zlib.net is not always there; the build checks the file)
    [[ -f $z ]] || curl -fsSL --retry 3 -o "$z" https://github.com/madler/zlib/releases/download/v1.3.2/zlib-1.3.2.tar.gz
    (cd "$v" && bash tools/setup-native-dependencies.sh)
    (cd "$v" && make > make.log 2>&1) || true; [[ -x $v/build/host/ps5-native-tool && -f $v/runtime/libc.prx ]] || { tail -40 "$v/make.log"; exit 1; }
    mesa=$(sed -n 's/^mesa_revision=${PS5_MESA_REVISION:-\(.*\)}$/\1/p' "$v/tools/build-radv.sh"); m=$parent/PS5_Mesa
    git init -q "$m"; git -C "$m" remote add origin https://github.com/mihawk-99/PS5_Mesa.git 2> /dev/null || true; git -C "$m" fetch -q --depth 1 origin "$mesa"
    (cd "$v" && bash tools/build-radv.sh release) || { tail -40 "$v"/.deps/work/*.log; exit 1; }
    rm -rf "$v/.deps/work"                           # (what is left is what a title is linked with, and its licences)
fi
