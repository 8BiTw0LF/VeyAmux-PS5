#!/usr/bin/env bash
# What can be tested without a console: the music's styles, and the helper with a folder made like the console's.
set -euo pipefail
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd); work=$(mktemp -d); trap 'kill ${pid:-} 2>/dev/null || true; rm -r "$work"' EXIT
gcc -O2 -w -c "$root/external/stb_vorbis.c" -o "$work/vorbis.o"
g++ -std=c++20 -O2 -Wall -I"$root/app" -I"$root/external" "$root/tests/music_test.cpp" "$root/app/music.cpp" "$work/vorbis.o" -o "$work/music"; "$work/music" "$root/title/assets"
g++ -std=c++20 -O1 -Wall -Wextra -Werror -I"$root/app" "$root/tests/pacing_test.cpp" -o "$work/pacing"; "$work/pacing"
g++ -std=c++20 -O1 -Wall -Wextra -Werror -iquote "$root/app" "$root/tests/cut_test.cpp" -o "$work/cut"; "$work/cut"
gcc -Wall -Wextra -Werror -fsanitize=address,undefined -g -DVEYD_HOST "$root/helper/veyamuxd.c" -o "$work/veyamuxd"
python3 "$root/tests/helper_test.py" "$work"
gcc -D_GNU_SOURCE -O2 -Wall -Wextra -Wno-return-type -I"$root/tests/stubs" "$root/tests/inside_test.c" "$root/helper/inside.c" -lpthread -o "$work/inside"; "$work/inside"
gcc -Wall -Wextra -Werror -fsanitize=address,undefined -g -DIMPORTS_LOWEST=4096 -I"$root/tests/stubs" "$root/tests/imports_test.c" "$root/helper/imports.c" -o "$work/imports"; "$work/imports"
gcc -D_GNU_SOURCE -O2 -fno-builtin -fno-jump-tables -fno-stack-protector -fcf-protection=none -Wall -Wextra -I"$root/tests/stubs" -c "$root/helper/hook.c" -o "$work/hook.o"
if readelf -SW "$work/hook.o" | grep -q "rela[.]\?vey_hook"; then echo "FAIL the code for the game refers to something outside itself"; exit 1; fi
gcc -D_GNU_SOURCE -O1 -Wall -Wextra -Wno-return-type -I"$root/tests/stubs" "$root/tests/hook_test.c" "$work/hook.o" -o "$work/hook"; "$work/hook"
gcc -D_GNU_SOURCE -Wall -Wextra "$root/tests/dns_test.c" "$root/installer/dns_ps5.c" "$root/installer/dns_packet.c" -lpthread -o "$work/dns"; "$work/dns"
"$root/installer/build.sh" pc "$work/installer"
python3 "$root/tests/installer_test.py" "$work"
