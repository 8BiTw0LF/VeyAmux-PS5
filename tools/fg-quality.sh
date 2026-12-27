#!/usr/bin/env bash
set -euo pipefail
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd); work=$(mktemp -d); trap 'rm -r "$work"' EXIT
gcc -O2 -Wall -Wextra -Werror -c "$root/framegen/veyamux/plan.c" -o "$work/plan.o"; g++ -std=c++20 -O2 -Wall "$root/tools/fg-quality.cpp" "$work/plan.o" -lvulkan -o "$work/q"; "$work/q" "$root/shaders/glsl/veyamux/fg-" "$@"
