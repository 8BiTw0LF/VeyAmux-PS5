#!/usr/bin/env bash
# tests/abyssal.sh OUT.ppm WIDTH HEIGHT FRAMES [flight seconds]: the demo's scene on this PC (tests/abyssal_test.cpp)
set -euo pipefail
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd); b=$root/build/abyssal-test; mkdir -p "$b"; flags=(-O2 -Wall -Wextra -Wno-missing-field-initializers -I"$root/external" -DVK_NO_PROTOTYPES -include "$root/ps5/third_party/volk/volk.h")
gcc -O2 -w -I"$root/external" -c "$root/ps5/third_party/volk/volk.c" -o "$b/volk.o"
for f in "$root"/app/abyssal/*.cpp "$root/tests/abyssal_test.cpp"; do g++ -std=c++20 "${flags[@]}" -c "$f" -o "$b/$(basename "$f").o" & done; wait
g++ "$b"/*.o -ldl -lpthread -o "$b/abyssal"; "$b/abyssal" "$root/shaders/glsl/veyamux/abyssal-" "$@"
