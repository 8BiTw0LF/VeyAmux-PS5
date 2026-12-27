#!/usr/bin/env bash
# Every core in cores/out runs a tiny game on this PC: tests/cores.sh [NAME...]. Needs clang 18 with libc++.
set -uo pipefail
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd); cd "$root"; b=build/tests; mkdir -p $b/pictures
python3 tests/core_games.py $b/games > /dev/null
[[ $b/core-run -nt app/retro.cpp && $b/core-run -nt tests/core_run.cpp && $b/core-run -nt app/core/loader.cpp && $b/core-run -nt app/core3d.cpp && $b/core-run -nt app/achievements.cpp && $b/core-run -nt app/netplay.cpp ]] || { bash media/build.sh pc > /dev/null; bash installer/net.sh pc > /dev/null; mkdir -p $b/rc; (cd $b/rc && clang-18 -O1 -w -c -DRC_CLIENT_SUPPORTS_HASH -DRC_DISABLE_LUA -I../../../external/rcheevos/include -I../../../external/rcheevos/src -I../../../external/libretro ../../../external/rcheevos/src/*.c ../../../external/rcheevos/src/r{api,cheevos,hash}/*.c) && clang++-18 -stdlib=libc++ -std=c++20 -O1 -Wno-everything -DPS5_HOST_REFERENCE -I.deps/net/pc/include -c app/media/net.cpp -o $b/rc/net.o && clang++-18 -stdlib=libc++ -std=c++20 -O1 -g -Wno-everything -DVEY_ELF_LOADER -DRC_CLIENT_SUPPORTS_HASH -DRC_DISABLE_LUA -rdynamic -Iexternal/rcheevos/include -Iexternal/rcheevos/src -Iexternal/libretro -I.deps/net/pc/include -Iexternal -Iexternal/tinygltf tests/core_run.cpp app/retro.cpp app/core3d.cpp app/core/loader.cpp app/achievements.cpp app/netplay.cpp $b/rc/*.o .deps/net/pc/lib/lib{curl,mbedtls,mbedx509,mbedcrypto}.a -o $b/core-run -lpthread -ldl -lm; } || exit 1
# the console's own C++ library, as one file VeyAmux's loader takes
if [[ ! -f $b/cxx.so ]]; then
    export PS5_CORE_SDK=${PS5_CORE_SDK:-$(bash ps5/tools/setup-sdk.sh)} PS5_CLANG=${PS5_CLANG:-$(command -v clang-18)} PS5_CORE_WORK=build/cores
    cores/sdk/c++ -shared -o $b/cxx.so -Wl,--whole-archive "$PS5_CORE_SDK"/target/lib/lib{c++,c++abi,unwind}.a -Wl,--no-whole-archive "$(clang-18 --print-resource-dir)/lib/linux/libclang_rt.builtins-x86_64.a" || exit 1
fi
[[ -s $b/cxx.txt ]] || llvm-nm-18 -D --defined-only $b/cxx.so | awk '{print $NF}' > $b/cxx.txt
mkdir -p /tmp/core-run/bios && cp -r cores/system/* /tmp/core-run/bios/
declare -A game=([2048]=- [mrboom]=- [fceumm]=nes.nes [nestopia]=nes.nes [mesen]=nes.nes [gambatte]=gb.gb [sameboy]=gbc.gbc [mgba]=gba.gba [vba_next]=gba.gba [bsnes]=snes.sfc [mesen-s]=snes.sfc [melonds]=nds.nds [mednafen_vb]=vb.vb [pokemini]=min.min [clownmdemu]=md.md
  [gearsystem]=sms.sms [gearcoleco]=col.col [mednafen_pce_fast]=pce.pce [mednafen_supergrafx]=sgx.pce [mednafen_ngp]=ngp.ngp [mednafen_wswan]=ws.ws [stella2014]=a26.a26 [a5200]=a52.a52 [prosystem]=a78.a78 [handy]=lynx.lnx [virtualjaguar]=jag.j64 [atari800]=xex.xex
  [vecx]=vec.vec [freeintv]=int.int [o2em]=o2.bin [potator]=sv.sv [vice_x64]=c64.prg [puae]=amiga.adf [fuse]=zx.sna [cap32]=amiga.adf [bluemsx]=msx.rom [dosbox_pure]=dos.com [prboom]=freedoom1.wad [pcsx_rearmed]=psx.exe [mednafen_psx]=psx.exe [mupen64plus_next]=n64.z64 [flycast]=dc.elf [ppsspp]=psp.elf)
bad=0
# (cores that draw with the graphics chip: here the processor plays it, so small pictures, few of them, and time)
mkdir -p /tmp/core-run/options; printf 'mupen64plus-parallel-rdp-upscaling = 1x\nmupen64plus-parallel-rdp-downscaling = disable\n' > /tmp/core-run/options/mupen64plus_next_libretro.txt
printf 'reicast_internal_resolution = 640x480\n' > /tmp/core-run/options/flycast_libretro.txt; printf 'ppsspp_internal_resolution = 960x544\n' > /tmp/core-run/options/ppsspp_libretro.txt
declare -A chip=([mupen64plus_next]=1 [flycast]=1 [ppsspp]=1)
for so in cores/out/*_libretro.so; do
    n=$(basename "$so" _libretro.so); [[ $# == 0 || " $* " == *" $n "* ]] || continue
    g=${game[$n]:-none.cue}; [[ $g == - ]] && g=$so || g=$b/games/$g
    t=60; f=200; [[ ${chip[$n]:-} ]] && t=200 f=120
    r=$(CORE_RUN_SECONDS=$t timeout $((t+60)) $b/core-run "$so" "$g" $f "$b/pictures/$n.ppm" $b/cxx.so $b/cxx.txt 2> "$b/$n.err" | tail -1); s=${PIPESTATUS[0]}
    printf '%-20s %s\n' "$n" "${r:-CRASHED (see $b/$n.err)}"; [[ $r == OK* ]] || bad=$((bad+1))
done
echo "$bad did not run"
