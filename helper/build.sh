#!/usr/bin/env bash
# The helper payload: helper/build.sh -> dist/veyamuxd.elf
# PS5_PAYLOAD_SDK is ps5-payload-dev/sdk (github.com/ps5-payload-dev/sdk) as it knows the newest firmwares: its start-up code
# needs the kernel's layout, and a payload built with an older one ends at once on a newer console.
set -euo pipefail
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd); sdk=${PS5_PAYLOAD_SDK:?set PS5_PAYLOAD_SDK to the payload SDK}
mkdir -p "$root/dist"; work=$(mktemp -d); trap 'rm -r "$work"' EXIT
"$sdk/bin/prospero-clang" -w -O2 -c "$root/helper/pt/pt.c" -o "$work/pt.o"
"$sdk/bin/prospero-clang" -std=c11 -D_DEFAULT_SOURCE -D__BSD_VISIBLE=1 -O2 -fno-builtin -fno-jump-tables -fno-stack-protector -Wall -Wextra -Werror -c "$root/helper/hook.c" -o "$work/hook.o"
# what goes into a game must stand alone
sections=$(readelf -SW "$work/hook.o"); grep -q ' vey_hook ' <<< "$sections"
if grep -q 'rela[.]\?vey_hook' <<< "$sections"; then echo "hook.c: the code for the game refers to something outside itself"; exit 1; fi
"$sdk/bin/prospero-clang" -std=c11 -D_DEFAULT_SOURCE -D__BSD_VISIBLE=1 -O2 -g -Wall -Wextra -Werror -o "$root/dist/veyamuxd.elf" "$root/helper/veyamuxd.c" "$root/helper/inside.c" "$root/helper/imports.c" "$work/hook.o" "$work/pt.o" -lSceSystemService -lSceUserService
"$sdk/bin/prospero-strip" --strip-debug "$root/dist/veyamuxd.elf" 2>/dev/null || true
ls -l "$root/dist/veyamuxd.elf"
