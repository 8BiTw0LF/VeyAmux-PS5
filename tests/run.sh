#!/usr/bin/env bash
# What can be tested without a console: the music's styles, and the helper with a folder made like the console's.
set -euo pipefail
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd); work=$(mktemp -d); trap 'kill ${pid:-} 2>/dev/null || true; rm -r "$work"' EXIT
gcc -O2 -w -c "$root/external/stb_vorbis.c" -o "$work/vorbis.o"
g++ -std=c++20 -O2 -Wall -I"$root/app" -I"$root/external" "$root/tests/music_test.cpp" "$root/app/music.cpp" "$work/vorbis.o" -o "$work/music"; "$work/music" "$root/title/assets"
g++ -std=c++20 -O1 -Wall -Wextra -Werror -I"$root/app" "$root/tests/pacing_test.cpp" -o "$work/pacing"; "$work/pacing"
g++ -std=c++20 -O1 -Wall -Wextra -Werror -iquote "$root/app" "$root/tests/cut_test.cpp" -o "$work/cut"; "$work/cut"
g++ -std=c++20 -O1 -Wall -Wextra -Werror -iquote "$root/app" "$root/tests/services_test.cpp" "$root/app/services.cpp" -o "$work/services"; "$work/services"
# films: Jellyfin and Plex against a made-up server, and the player against films made here
"$root/installer/net.sh" pc > /dev/null; "$root/media/build.sh" pc > /dev/null; n=$root/.deps/net/pc; m=$root/.deps/media/pc; export NO_PROXY=127.0.0.1 no_proxy=127.0.0.1
python3 "$root/tests/films.py" "$work/films" 2> /dev/null; python3 "$root/tests/media_server.py" "$work/films" 18600 "$work/media.log" & server=$!; trap 'kill ${pid:-} ${server:-} 2>/dev/null || true; rm -r "$work"' EXIT
curls=("$n"/lib/libcurl.a "$n"/lib/libmbedtls.a "$n"/lib/libmbedx509.a "$n"/lib/libmbedcrypto.a); film=("$m"/lib/libavformat.a "$m"/lib/libavcodec.a "$m"/lib/libswresample.a "$m"/lib/libavutil.a "$m"/lib/libdav1d.a)
build=(g++ -std=c++20 -O1 -g -Wall -Wextra -Werror -Wno-missing-field-initializers -Wno-deprecated-declarations -fsanitize=address,undefined -DPS5_HOST_REFERENCE -isystem "$n/include" -isystem "$m/include")
"${build[@]}" "$root/tests/library_test.cpp" "$root/app/media/library.cpp" "$root/app/media/net.cpp" "${curls[@]}" -lpthread -o "$work/library"; "$work/library" http://127.0.0.1:18600 "$work/lib/media" "$work/media.log"
"${build[@]}" "$root/tests/player_test.cpp" "$root/app/media/player.cpp" "$root/app/media/net.cpp" "${film[@]}" "${curls[@]}" -lpthread -lm -o "$work/player"; "$work/player" "$work/films"
gcc -Wall -Wextra -Werror -fsanitize=address,undefined -g -DVEYD_HOST "$root/helper/veyamuxd.c" -o "$work/veyamuxd"
python3 "$root/tests/helper_test.py" "$work"
gcc -Wall -Wextra -Werror -fsanitize=address,undefined -g -DIMPORTS_LOWEST=4096 -I"$root/tests/stubs" "$root/tests/imports_test.c" "$root/helper/imports.c" -o "$work/imports"; "$work/imports"
gcc -D_GNU_SOURCE -Os -fno-builtin -fno-jump-tables -fno-stack-protector -fcf-protection=none -Wall -Wextra -I"$root/tests/stubs" -DHOOK_BY_TABLES=1 -c "$root/helper/hook.c" -o "$work/hook.o"
if readelf -SW "$work/hook.o" | grep -q "rela[.]\?vey_hook"; then echo "FAIL the code for the game refers to something outside itself"; exit 1; fi
gcc -Wall -Wextra -Werror -fsanitize=address,undefined -g -DRAW_LOWEST=4096 -I"$root/tests/stubs" "$root/tests/raw_test.c" "$root/helper/raw.c" -o "$work/raw"; "$work/raw"
gcc -Wall -Wextra -Werror -fsanitize=address,undefined -g "$root/tests/room_test.c" "$root/helper/room.c" -o "$work/room"; "$work/room" "$root/dist/PPSA99271/eboot.bin"
gcc -D_GNU_SOURCE -O1 -Wall -Wextra -Werror -I"$root/tests/stubs" "$root/tests/hook_test.c" "$work/hook.o" -lpthread -o "$work/hook"; "$work/hook"
# as the console gets it: pages are never reached by the tables
gcc -D_GNU_SOURCE -Os -fno-builtin -fno-jump-tables -fno-stack-protector -fcf-protection=none -Wall -Wextra -I"$root/tests/stubs" -c "$root/helper/hook.c" -o "$work/hook0.o"
gcc -D_GNU_SOURCE -O1 -Wall -Wextra -Werror -I"$root/tests/stubs" "$root/tests/hook_test.c" "$work/hook0.o" -lpthread -o "$work/hook0"; "$work/hook0" plain
shaders=(-DSHADERS="\"$root/framegen/veyamux/built\"" "$root/helper/frames.c" "$root/helper/shaders.c" "$root/helper/fgng/gpu/ng_gpu_words.c" "$root/framegen/veyamux/plan.c")
gcc -Wall -Wextra -Werror -fsanitize=undefined -fno-sanitize-recover -g "$root/tests/frames_test.c" "${shaders[@]}" -o "$work/frames"; "$work/frames"
gcc -D_GNU_SOURCE -O1 -Wall -Wextra -Werror -I"$root/tests/stubs" "$root/tests/director_test.c" "$work/hook0.o" -DLOOKS=90 "$root/helper/director.c" "${shaders[@]}" -o "$work/director"; "$work/director"
gcc -D_GNU_SOURCE -Wall -Wextra "$root/tests/dns_test.c" "$root/installer/dns_ps5.c" "$root/installer/dns_packet.c" -lpthread -o "$work/dns"; "$work/dns"
"$root/installer/build.sh" pc "$work/installer"
python3 "$root/tests/installer_test.py" "$work"
