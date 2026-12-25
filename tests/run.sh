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
mini="-DMINIZ_NO_STDIO -DMINIZ_NO_TIME -DMINIZ_NO_ARCHIVE_WRITING_APIS -DMINIZ_NO_ZLIB_APIS"
gcc -w -O1 $mini -c "$root/installer/miniz/miniz.c" -o "$work/miniz.o"
gcc -std=gnu11 -Wall -Wextra -Werror -fsanitize=address,undefined -g $mini -DVEYI_HOST "$root/installer/installer.c" "$work/miniz.o" -o "$work/installer"
python3 "$root/tests/installer_test.py" "$work"
