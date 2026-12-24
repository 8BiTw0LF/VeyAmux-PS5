#!/usr/bin/env bash
# Builds libretro cores for the PS5, as VeyAmux loads them.
#
#   cores/build.sh NAME...      those in cores/list.txt with these names (all: every one)
#
# Each is fetched at the revision in the list into $PS5_CORE_SOURCES (default: ../cores beside this repository), built with
# cores/sdk/cc, checked, and put in cores/out/NAME_libretro.so. PS5_CORE_SDK is a PS5 payload SDK; without it the one the title
# itself is built with (ps5/tools/setup-sdk.sh). A core of your own: add a line to the list, or read docs/CORES.md.
set -uo pipefail
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd); sdkdir="$root/cores/sdk"; sources=${PS5_CORE_SOURCES:-$root/../cores}; out="$root/cores/out"
export PS5_CORE_SDK=${PS5_CORE_SDK:-$(bash "$root/ps5/tools/setup-sdk.sh")} PS5_CLANG=${PS5_CLANG:-$(command -v clang-18 || command -v clang)}
export PS5_PAYLOAD_SDK=$PS5_CORE_SDK PS5_CORE_WORK="$root/build/cores"
mkdir -p "$PS5_CORE_WORK" "$out" "$sources"
"$PS5_CORE_SDK/bin/prospero-clang++" -std=c++11 -O2 -fPIC -fno-exceptions -fno-rtti -c "$sdkdir/core_runtime.cpp" -o "$PS5_CORE_WORK/core_runtime.o" || exit 1
wanted=" $* "; failed=()
while IFS='|' read -r name repo rev dir so args; do
    [[ -z $name || $name == \#* ]] && continue
    [[ $wanted == *" all "* || $wanted == *" $name "* ]] || continue
    src="$sources/$name"; log="$PS5_CORE_WORK/$name.log"; began=$SECONDS
    if [[ ! -d $src/.git ]]; then
        git init -q "$src" && git -C "$src" remote add origin "https://github.com/$repo.git" && git -C "$src" fetch -q --depth 1 origin "$rev" && git -C "$src" checkout -q FETCH_HEAD && git -C "$src" submodule update -q --init --recursive --depth 1
    fi
    [[ $(git -C "$src" rev-parse HEAD 2>/dev/null) == "$rev" ]] || { echo "$name: the source is not at $rev" >&2; failed+=("$name"); continue; }
    git -C "$src" clean -qfdx; git -C "$src" submodule -q foreach --recursive 'git clean -qfdx' ; git -C "$src" checkout -q -f HEAD
    [[ -f $root/cores/patches/$name.patch ]] && { git -C "$src" apply "$root/cores/patches/$name.patch" || { failed+=("$name"); continue; }; }
    if [[ $args == cmake* ]]; then
        read -ra more <<< "${args#cmake}"
        [[ -f $sdkdir/$name.cmake ]] && more=(-C "$sdkdir/$name.cmake" "${more[@]}")
        [[ -f $sdkdir/$name.sh ]] && source "$sdkdir/$name.sh"
        cmake -S "$src/$dir" -B "$src/build-ps5" -DCMAKE_SYSTEM_NAME=FreeBSD -DCMAKE_SYSTEM_PROCESSOR=x86_64 -DCMAKE_BUILD_TYPE=Release -DCMAKE_TRY_COMPILE_TARGET_TYPE=STATIC_LIBRARY -DCMAKE_C_COMPILER="$sdkdir/cc" -DCMAKE_CXX_COMPILER="$sdkdir/c++" \
            -DCMAKE_AR="$PS5_CORE_SDK/bin/prospero-ar" -DCMAKE_RANLIB="$PS5_CORE_SDK/bin/prospero-ranlib" "${more[@]}" > "$log" 2>&1 && cmake --build "$src/build-ps5" --target "$(basename "$so" .so)" -j"${JOBS:-3}" >> "$log" 2>&1
    else
        read -ra more <<< "$args"
        make -C "$src/$dir" -j"${JOBS:-3}" platform=unix CC="$sdkdir/cc" CXX="$sdkdir/c++" LD="$sdkdir/c++" AR="$PS5_CORE_SDK/bin/prospero-ar" HAVE_CDROM=0 HAVE_PHYSICAL_CDROM=0 "${more[@]}" > "$log" 2>&1
    fi
    if [[ $? != 0 || ! -f $src/$so ]]; then echo "$name: FAILED"; grep -E "error|Error" "$log" | head -5; failed+=("$name"); continue; fi
    "$PS5_CORE_SDK/bin/llvm-strip" --strip-unneeded -o "$out/${name}_libretro.so" "$src/$so" 2>/dev/null
    python3 "$sdkdir/check-core.py" "$out/${name}_libretro.so" > /dev/null 2>> "$log" || { cp "$src/$so" "$out/${name}_libretro.so"; python3 "$sdkdir/check-core.py" "$out/${name}_libretro.so" > /dev/null || { rm "$out/${name}_libretro.so"; failed+=("$name"); continue; }; }
    printf '%-22s %4d s %9d bytes\n' "$name" $((SECONDS - began)) "$(stat -c %s "$out/${name}_libretro.so")"
done < "$root/cores/list.txt"
(( ${#failed[@]} )) && { echo "failed: ${failed[*]}"; exit 1; }; exit 0
