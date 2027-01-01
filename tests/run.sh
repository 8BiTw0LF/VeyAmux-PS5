#!/usr/bin/env bash
# What can be tested without a console: the music's styles, and the helper with a folder made like the console's.
set -euo pipefail
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd); work=$(mktemp -d); trap 'kill ${tube:-} ${pid:-} 2>/dev/null || true; rm -r "$work"' EXIT
gcc -O2 -w -c "$root/external/stb_vorbis.c" -o "$work/vorbis.o"
g++ -std=c++20 -O2 -Wall -I"$root/app" -I"$root/external" "$root/tests/music_test.cpp" "$root/app/music.cpp" "$work/vorbis.o" -o "$work/music"; "$work/music" "$root/title/assets"
g++ -std=c++20 -O1 -Wall -Wextra -Werror -I"$root/app" "$root/tests/pacing_test.cpp" -o "$work/pacing"; "$work/pacing"
g++ -std=c++20 -O1 -Wall -Wextra -Werror -fsanitize=address,undefined "$root/tests/reserve_test.cpp" -o "$work/reserve"; "$work/reserve"
sed 's/inout vec2 /vec2 \&/; s/\([0-9]\.\)\([^0-9f]\)/\1f\2/g; s/\([0-9]\.[0-9e-]*[0-9]\)\([^0-9f.]\)/\1f\2/g; s/\([^0-9A-Za-z_]\.[0-9][0-9]*\)/\1f/g' "$root/shaders/glsl/veyamux/sgsr.glsl" | grep -v '^Redist' > "$work/sgsr.inc"; g++ -std=c++20 -O2 -Wall -Wextra -Werror -isystem "$root/external" -isystem "$root/external/glm" -I"$work" "$root/tests/enlarge_test.cpp" -o "$work/enlarge"; "$work/enlarge"
g++ -std=c++20 -O1 -Wall -Wextra -Werror -fsanitize=address,undefined "$root/tests/rewind_test.cpp" -o "$work/rewind"; "$work/rewind"
g++ -std=c++20 -O1 -Wall -Wextra -Werror -iquote "$root/app" "$root/tests/cut_test.cpp" -o "$work/cut"; "$work/cut"
g++ -std=c++20 -O1 -Wall -Wextra -Werror -iquote "$root/app" "$root/tests/services_test.cpp" "$root/app/services.cpp" -o "$work/services"; "$work/services"
g++ -std=c++20 -O1 -Wall -Wextra -Werror -iquote "$root/app" "$root/tests/recent_test.cpp" "$root/app/recent.cpp" "$root/app/services.cpp" -o "$work/recent"; "$work/recent" "$work"
# films: Jellyfin and Plex against a made-up server, and the player against films made here
"$root/installer/net.sh" pc > /dev/null; "$root/media/build.sh" pc > /dev/null; n=$root/.deps/net/pc; m=$root/.deps/media/pc; export NO_PROXY=127.0.0.1 no_proxy=127.0.0.1
python3 "$root/tests/films.py" "$work/films" 2> /dev/null; python3 "$root/tests/media_server.py" "$work/films" 18600 "$work/media.log" & server=$!; trap 'kill ${tube:-} ${pid:-} ${server:-} 2>/dev/null || true; rm -r "$work"' EXIT
curls=("$n"/lib/libcurl.a "$n"/lib/libmbedtls.a "$n"/lib/libmbedx509.a "$n"/lib/libmbedcrypto.a); film=("$m"/lib/libavformat.a "$m"/lib/libavcodec.a "$m"/lib/libswresample.a "$m"/lib/libswscale.a "$m"/lib/libavutil.a "$m"/lib/libdav1d.a)
build=(g++ -std=c++20 -O1 -g -Wall -Wextra -Werror -Wno-missing-field-initializers -Wno-deprecated-declarations -fsanitize=address,undefined -DPS5_HOST_REFERENCE -isystem "$n/include" -isystem "$m/include")
# (as a title on the console sees its sockets: this is where every request failed once)
gcc -shared -fPIC -w "$root/tests/title_net.c" -o "$work/title.so" -ldl; g++ -std=c++20 -O1 -DPS5_HOST_REFERENCE -isystem "$n/include" "$root/tests/net_test.cpp" "$root/app/media/net.cpp" "${curls[@]}" -lpthread -o "$work/net"; sleep .5; LD_PRELOAD="$work/title.so" "$work/net" http://127.0.0.1:18600
"${build[@]}" "$root/tests/library_test.cpp" "$root/app/media/library.cpp" "$root/app/media/files.cpp" "$root/app/media/net.cpp" "${curls[@]}" -lpthread -o "$work/library"; "$work/library" http://127.0.0.1:18600 "$work/lib/media" "$work/media.log"
"${build[@]}" -DVEY_CHIP "$root/tests/player_test.cpp" "$root/tests/videodec2_fake.cpp" "$root"/app/media/{player,chip,head,net}.cpp "${film[@]}" "${curls[@]}" -lpthread -lm -o "$work/player"; "$work/player" "$work/films"; "$work/player" "$work/films" "" chip
python3 "$root/tests/covers/server.py" 18500 "$work/covers.log" & tube=$!; touch "$work/covers.log"; sleep .7
"${build[@]}" -isystem "$root/external/libretro" "$root/tests/covers_test.cpp" "$root"/app/{library,titles}.cpp "$root/app/media/net.cpp" "${curls[@]}" -lpthread -o "$work/covers"; VEYAMUX_THUMBS=http://127.0.0.1:18500 VEYAMUX_THUMBS_RAW=http://127.0.0.1:18500 VEYAMUX_THUMBS_API=http://127.0.0.1:18500 "$work/covers" "$work/retrofiles" "$work/covers.log"; kill $tube
python3 "$root/tests/tube/server.py" "$work/tubefiles" 18800 "$work/tube.log" & tube=$!; for _ in $(seq 200); do [[ -f $work/tubefiles/done ]] && break; sleep .3; done; sleep 1; mkdir "$work/yt"
"${build[@]}" -DVEY_CHIP "$root/tests/tube_test.cpp" "$root/tests/videodec2_fake.cpp" "$root"/app/tube/{read,sabr,tube}.cpp "$root"/app/media/{hls,player,chip,head,net}.cpp "${film[@]}" "${curls[@]}" -lpthread -lm -o "$work/tube"; "$work/tube" http://127.0.0.1:18800 "$work/yt" "$work/tube.log"; kill $tube
python3 "$root/tests/twitch/server.py" "$work/twitchfiles" 18900 "$work/twitch.log" & tube=$!; for _ in $(seq 200); do [[ -f $work/twitchfiles/on ]] && break; sleep .3; done; sleep 1
"${build[@]}" -DVEY_CHIP "$root/tests/twitch_test.cpp" "$root/tests/videodec2_fake.cpp" "$root"/app/twitch/{account,live,twitch}.cpp "$root"/app/media/{hls,player,chip,head,net}.cpp "${film[@]}" "${curls[@]}" -lpthread -lm -o "$work/twitch"; "$work/twitch" http://127.0.0.1:18900 http://127.0.0.1:18901 "$work/yt" "$work/twitch.log"; kill $tube
g++ -std=c++20 -O2 -Wall -Wextra -Werror "$root/tests/head_test.cpp" "$root/app/media/head.cpp" -o "$work/head"; "$work/head"
# RetroAchievements and netplay: the real RetroPlayer with a made-up core, against a made-up server and another process
ra=(-DRC_CLIENT_SUPPORTS_HASH -DRC_DISABLE_LUA -isystem "$root/external/rcheevos/include" -isystem "$root/external/rcheevos/src" -isystem "$root/external/libretro"); mkdir "$work/rc"
(cd "$work/rc" && gcc -O1 -w -c "${ra[@]}" "$root"/external/rcheevos/src/*.c "$root"/external/rcheevos/src/r{api,cheevos,hash}/*.c); gcc -O1 -shared -fPIC "$root/tests/retro/core.c" -o "$work/fake_libretro.so"
"${build[@]}" "${ra[@]}" -isystem "$root/external" -isystem "$root/external/tinygltf" "$root/tests/online_test.cpp" "$root"/app/{retro,core3d,achievements,netplay}.cpp "$root/app/media/net.cpp" "$work"/rc/*.o "${curls[@]}" -lpthread -ldl -o "$work/online"
python3 "$root/tests/retro/server.py" 18700 "$work/ra.log" & club=$!; trap 'kill ${tube:-} ${pid:-} ${server:-} ${club:-} 2>/dev/null || true; rm -r "$work"' EXIT; sleep .5
VEYAMUX_RA=http://127.0.0.1:18700 "$work/online" "$work/online-files" "$work/fake_libretro.so" "$work/ra.log"
# Moonlight against a made-up PC that really streams: found, paired, played, in both codecs, with FFmpeg and the made-up decoder
ml=$root/external/moonlight-common-c; mi=(-I"$ml/src" -I"$ml/enet/include" -I"$ml/nanors" -I"$ml/nanors/deps" -I"$ml/nanors/deps/obl" -I"$n/include"); mkdir "$work/ml"; python3 "$root/tests/live/media.py" "$work/live"
(cd "$work/ml" && gcc -O2 -w -c -DNDEBUG -DUSE_PSA_CRYPTO -DHAS_SOCKLEN_T=1 -DHAS_POLL=1 -DHAS_INET_PTON=1 -DHAS_INET_NTOP=1 -DHAS_MSGHDR_FLAGS=1 -DHAS_FCNTL=1 -DHAS_IOCTL=1 -DHAS_GETADDRINFO=1 -DHAS_GETNAMEINFO=1 "${mi[@]}" "$ml"/src/*.c "$ml"/enet/{callbacks,compress,host,list,packet,peer,protocol,unix}.c "$ml/nanors/rs.c" "$ml"/nanors/deps/obl/oblas_{common,lite}.c)
g++ -std=c++20 -O1 -w "${mi[@]}" "$root/tests/live/host.cpp" "$work"/ml/{callbacks,compress,host,list,packet,peer,protocol,unix}.o "${curls[@]}" -lpthread -o "$work/host"
"${build[@]}" -DVEY_CHIP -isystem "$ml/src" "$root/tests/live_test.cpp" "$root/tests/videodec2_fake.cpp" "$root"/app/live/{live,moonlight,triggers}.cpp "$root"/app/media/{chip,head,net}.cpp "$work"/ml/*.o "${film[@]}" "${curls[@]}" -lpthread -lm -o "$work/live_test"
for run in h264 "hevc chip"; do
    set -- $run; PC_CODEC=$1 python3 "$root/tests/live/pc.py" 2468 "$work/host" "$work/live" "$work/$1.log" > "$work/pc.txt" & pc=$!; trap 'kill ${tube:-} ${pid:-} ${server:-} ${club:-} ${pc:-} 2>/dev/null || true; pkill -f "$work/host" || true; rm -r "$work"' EXIT
    until grep -q ready "$work/pc.txt"; do sleep .2; done; VEYAMUX_SUNSHINE=127.0.0.1 "$work/live_test" "$work/keep-$1" "$work/$1.log" ${2:-}; kill $pc; wait $pc 2>/dev/null || true
done
gcc -Wall -Wextra -Werror -fsanitize=address,undefined -g -DVEYD_HOST "$root/helper/veyamuxd.c" -o "$work/veyamuxd"
python3 "$root/tests/helper_test.py" "$work"
gcc -Wall -Wextra -Werror -fsanitize=address,undefined -g -DIMPORTS_LOWEST=4096 -I"$root/tests/stubs" "$root/tests/imports_test.c" "$root/helper/imports.c" -o "$work/imports"; "$work/imports"
gcc -D_GNU_SOURCE -Os -fno-builtin -fno-jump-tables -fno-stack-protector -fcf-protection=none -Wall -Wextra -I"$root/tests/stubs" -DHOOK_BY_TABLES=1 -c "$root/helper/hook.c" -o "$work/hook.o"
if readelf -SW "$work/hook.o" | grep -q "rela[.]\?vey_\(hook\|more\)"; then echo "FAIL the code for the game refers to something outside itself"; exit 1; fi
if readelf -SW "$work/hook.o" | grep -q "rela[.]\?vey_\(old\|ask\)"; then echo "FAIL the code for a PS4 game refers to something outside itself"; exit 1; fi
gcc -Wall -Wextra -Werror -fsanitize=address,undefined -g -DRAW_LOWEST=4096 -I"$root/tests/stubs" "$root/tests/raw_test.c" "$root/helper/raw.c" -o "$work/raw"; "$work/raw"
gcc -Wall -Wextra -Werror -fsanitize=address,undefined -g "$root/tests/room_test.c" "$root/helper/room.c" -o "$work/room"; "$work/room" "$root/dist/PPSA99271/eboot.bin"
gcc -D_GNU_SOURCE -O1 -Wall -Wextra -Werror -I"$root/tests/stubs" "$root/tests/hook_test.c" "$work/hook.o" -lpthread -o "$work/hook"; "$work/hook"
# as the console gets it: pages are never reached by the tables
gcc -D_GNU_SOURCE -Os -fno-builtin -fno-jump-tables -fno-stack-protector -fcf-protection=none -Wall -Wextra -I"$root/tests/stubs" -c "$root/helper/hook.c" -o "$work/hook0.o"
gcc -D_GNU_SOURCE -O1 -Wall -Wextra -Werror -I"$root/tests/stubs" "$root/tests/hook_test.c" "$work/hook0.o" -lpthread -o "$work/hook0"; "$work/hook0" plain
# 120 Hz for a game that does not ask for it: a made-up shell
gcc -D_GNU_SOURCE -Os -fno-builtin -fno-jump-tables -fno-stack-protector -fcf-protection=none -Wall -Wextra -I"$root/tests/stubs" -c "$root/helper/shell.c" -o "$work/shell.o"
if readelf -SW "$work/shell.o" | grep -q "rela[.]\?vey_shell"; then echo "FAIL the code for the shell refers to something outside itself"; exit 1; fi
gcc -D_GNU_SOURCE -O1 -Wall -Wextra -Werror -I"$root/tests/stubs" "$root/tests/shell_test.c" "$work/hook0.o" "$work/shell.o" -lpthread -o "$work/shell"; "$work/shell"
# more memory for PS4 games on the Pro: a made-up shell and kernel
gcc -D_GNU_SOURCE -Os -fno-builtin -fno-jump-tables -fno-stack-protector -fcf-protection=none -Wall -Wextra -I"$root/tests/stubs" -DMORE_LOWEST=4096 -c "$root/helper/more.c" -o "$work/more.o"
if readelf -SW "$work/more.o" | grep -q "rela[.]\?vey_mount"; then echo "FAIL the code for the shell refers to something outside itself"; exit 1; fi
gcc -D_GNU_SOURCE -O1 -Wall -Wextra -Werror -I"$root/tests/stubs" "$root/tests/more_test.c" "$work/hook0.o" "$work/more.o" -lpthread -o "$work/more"; "$work/more"
shaders=(-DSHADERS="\"$root/framegen/veyamux/built\"" -DCRT_SHADERS="\"$root/framegen/crt/built\"" "$root/helper/frames.c" "$root/helper/shaders.c" "$root/helper/panel.c" "$root/helper/fgng/gpu/ng_gpu_words.c" "$root/framegen/veyamux/plan.c")
gcc -Wall -Wextra -Werror -fsanitize=undefined,address -g "$root/tests/panel_test.c" "$root/helper/panel.c" -o "$work/panel"; "$work/panel"
gcc -Wall -Wextra -Werror -fsanitize=undefined -fno-sanitize-recover -g "$root/tests/frames_test.c" "${shaders[@]}" -o "$work/frames"; "$work/frames"
gcc -D_GNU_SOURCE -O1 -Wall -Wextra -Werror -I"$root/tests/stubs" "$root/tests/director_test.c" "$work/hook0.o" -DLOOKS=90 "$root/helper/director.c" "${shaders[@]}" -o "$work/director"; "$work/director"
# PS4 games: the shaders for that chip run in a model of it, then a made-up game the whole way
gcc -O2 -Wall -Wextra -Werror -Wno-misleading-indentation "$root/tests/old_test.c" "${shaders[@]}" -lm -o "$work/old"; "$work/old"
gcc -O3 -Wall -Wextra -Werror -Wno-misleading-indentation "$root/tests/old_fg_test.c" "${shaders[@]}" -lm -o "$work/oldfg"; "$work/oldfg"
gcc -D_GNU_SOURCE -O2 -Wall -Wextra -Werror -Wno-misleading-indentation -I"$root/tests/stubs" "$root/tests/old_game_test.c" "$work/hook0.o" -DLOOKS=90 "$root/helper/director.c" "${shaders[@]}" -lm -o "$work/oldgame"; "$work/oldgame"
gcc -D_GNU_SOURCE -Wall -Wextra "$root/tests/dns_test.c" "$root/installer/dns_ps5.c" "$root/installer/dns_packet.c" -lpthread -o "$work/dns"; "$work/dns"
"$root/installer/build.sh" pc "$work/installer"
python3 "$root/tests/installer_test.py" "$work"
