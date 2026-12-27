#!/usr/bin/env bash
# FFmpeg and dav1d for the player: media/build.sh ps5|pc -> .deps/media/<which>. Everything FFmpeg can read and decode: no encoders, no network
# (app/media brings its own), nothing from the machine it is built on, and none of the kinds of files that open other files.
set -euo pipefail
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd); which=${1:?ps5 or pc}; out=$root/.deps/media/$which; src=$root/.deps/media/src; jobs=$(nproc)
[[ -f $out/lib/libavcodec.a ]] && exit 0
mkdir -p "$src" "$out"; cd "$src"
get() { [[ -f $1 ]] || curl -fsSL -o "$1" "$2"; echo "$3  $1" | sha256sum -c --quiet; }
get ffmpeg.tar.gz https://github.com/FFmpeg/FFmpeg/archive/refs/tags/n7.1.2.tar.gz "8cb1bb8cfa9aeae13279b4da42ae8307ae6777456d4270f2e603c95aa08ca8ef"
get dav1d.tar.gz https://github.com/videolan/dav1d/archive/refs/tags/1.5.1.tar.gz "fa635e2bdb25147b1384007c83e15de44c589582bb3b9a53fc1579cb9d74b695"
work=$(mktemp -d); trap 'rm -r "$work"' EXIT; cd "$work"; tar xf "$src/ffmpeg.tar.gz"; tar xf "$src/dav1d.tar.gz"
cross=(); meson=()
if [[ $which == ps5 ]]; then
    bin=${PS5_PAYLOAD_SDK:?set PS5_PAYLOAD_SDK to the payload SDK}/bin
    cross=(--enable-cross-compile --target-os=freebsd --arch=x86_64 --cpu=znver2 --cc="$bin/prospero-clang" --cxx="$bin/prospero-clang++" --ar="$bin/prospero-ar" --ranlib="$bin/prospero-ranlib" --nm="$bin/prospero-nm" --strip="$bin/prospero-strip")
    cat > cross.ini <<I
[binaries]
c = '$bin/prospero-clang'
ar = '$bin/prospero-ar'
strip = '$bin/prospero-strip'
nasm = 'nasm'
[host_machine]
system = 'freebsd'
cpu_family = 'x86_64'
cpu = 'znver2'
endian = 'little'
I
    meson=(--cross-file cross.ini); arch=-march=znver2
else arch=-march=x86-64-v3; fi
meson setup d dav1d-1.5.1 "${meson[@]}" --prefix "$out" --libdir lib --default-library static --buildtype release -Denable_tools=false -Denable_tests=false -Dc_args="$arch -fPIC -ffunction-sections" > "$out/dav1d.log" 2>&1 || { tail -30 "$out/dav1d.log"; exit 1; }
ninja -C d install >> "$out/dav1d.log" 2>&1 || { tail -30 "$out/dav1d.log"; exit 1; }
cd FFmpeg-n7.1.2
PKG_CONFIG_PATH=$out/lib/pkgconfig:$out/libdata/pkgconfig ./configure "${cross[@]}" --prefix="$out" --pkg-config=pkg-config --pkg-config-flags=--static --enable-static --disable-shared --enable-pic --disable-autodetect --disable-everything --disable-programs --disable-doc --disable-debug \
    --disable-avdevice --disable-avfilter --enable-swscale --disable-postproc --disable-network --disable-iconv --enable-libdav1d --extra-cflags="$arch -ffunction-sections" \
    --enable-decoders --enable-parsers --enable-bsfs --enable-demuxers --enable-protocol=file --disable-decoder=av1 \
    --disable-demuxer=concat,dash,hls,imf,image2,image2pipe,rtsp,rtp,sdp,sap,tee > "$out/ffmpeg.log" 2>&1 || { tail -5 "$out/ffmpeg.log"; tail -30 ffbuild/config.log; exit 1; }
make -j"$jobs" install >> "$out/ffmpeg.log" 2>&1 || { grep -n "error" "$out/ffmpeg.log" | head -20; exit 1; }
ls -l "$out/lib"/*.a
