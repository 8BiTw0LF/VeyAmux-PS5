# Read by cores/build.sh before PPSSPP: its FFmpeg (film and sound in games), and what the console's library has not.
# The choices are those of PS5_RetroArch's tools/build-ppsspp.sh, Copyright (C) 2026 Mihawk, GPL-3.0-or-later.
ff="$PS5_CORE_WORK/ppsspp-ffmpeg"
"$PS5_CORE_SDK/bin/prospero-clang++" -std=c++17 -O2 -fPIC -c "$sdkdir/ppsspp-shims.cpp" -o "$PS5_CORE_WORK/ppsspp-shims.o"
if [[ ! -f $ff/lib/libavcodec.a ]]; then
    rm -rf "$ff" "$ff-build"; mkdir -p "$ff-build"
    (cd "$ff-build" && "$src/ffmpeg/configure" --prefix="$ff" --enable-cross-compile --target-os=freebsd --arch=x86_64 --cc="$PS5_CORE_SDK/bin/prospero-clang" --ar="$PS5_CORE_SDK/bin/prospero-ar" \
        --ranlib="$PS5_CORE_SDK/bin/prospero-ranlib" --nm=nm --disable-shared --enable-static --enable-pic --disable-asm --disable-zlib --disable-everything --disable-avdevice --disable-filters --disable-programs \
        --disable-network --disable-avfilter --disable-postproc --disable-encoders --disable-doc --disable-debug --extra-cflags="-D__STDC_CONSTANT_MACROS -O2 -fPIC -w" \
        --enable-decoder=h264,mpeg4,h263,h263p,mpeg2video,mjpeg,mjpegb,aac,aac_latm,atrac3,atrac3p,mp3,pcm_s16le,pcm_s8 --enable-demuxer=h264,h263,m4v,mpegps,mpegvideo,avi,mp3,aac,pmp,oma,pcm_s16le,pcm_s8,wav \
        --enable-parser=h264,mpeg4video,mpegvideo,aac,aac_latm,mpegaudio --enable-protocol=file && make -j"${JOBS:-3}" && make install) > "$PS5_CORE_WORK/ppsspp-ffmpeg.log" 2>&1
fi
more+=(-DFFMPEG_DIR="$ff" "-DCMAKE_SHARED_LINKER_FLAGS=$PS5_CORE_WORK/ppsspp-shims.o" "-DCMAKE_C_FLAGS=-Dstatic_assert=_Static_assert -DZSTD_TRACE=0")
# the fonts and tables it reads while it runs: cores/stage.py puts them with the BIOS files VeyAmux brings
rm -rf "$out/system/PPSSPP"; mkdir -p "$out/system"; cp -r "$src/assets" "$out/system/PPSSPP"
