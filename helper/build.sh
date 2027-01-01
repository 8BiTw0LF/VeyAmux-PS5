#!/usr/bin/env bash
# The helper payload: helper/build.sh -> dist/veyamuxd.elf
# PS5_PAYLOAD_SDK is ps5-payload-dev/sdk (github.com/ps5-payload-dev/sdk) as it knows the newest firmwares: its start-up code
# needs the kernel's layout, and a payload built with an older one ends at once on a newer console.
set -euo pipefail
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd); sdk=${PS5_PAYLOAD_SDK:?set PS5_PAYLOAD_SDK to the payload SDK}
mkdir -p "$root/dist"; work=$(mktemp -d); trap 'rm -r "$work"' EXIT
for one in hook shell more; do "$sdk/bin/prospero-clang" -std=c11 -D_DEFAULT_SOURCE -D__BSD_VISIBLE=1 -Os -fno-builtin -fno-jump-tables -fno-stack-protector -Wall -Wextra -Werror -c "$root/helper/$one.c" -o "$work/$one.o"; done
# (raw.c is left out on purpose: see HOOK_BY_TABLES in hook.c)
# what goes into a game must stand alone
sections=$(readelf -SW "$work/hook.o"); grep -q ' vey_hook ' <<< "$sections"
shell=$(readelf -SW "$work/shell.o"); grep -q ' vey_shell ' <<< "$shell"
mount=$(readelf -SW "$work/more.o"); grep -q ' vey_mount ' <<< "$mount"
if grep -q 'rela[.]\?vey_mount' <<< "$mount"; then echo "more.c: the code for the shell refers to something outside itself"; exit 1; fi
if grep -q 'rela[.]\?vey_shell' <<< "$shell"; then echo "shell.c: the code for the shell refers to something outside itself"; exit 1; fi
if grep -q 'rela[.]\?vey_\(hook\|old\|more\|ask\)' <<< "$sections"; then echo "hook.c: the code for the game refers to something outside itself"; exit 1; fi
"$sdk/bin/prospero-clang" -std=c11 -D_DEFAULT_SOURCE -D__BSD_VISIBLE=1 -O2 -g -DSHADERS="\"$root/framegen/veyamux/built\"" -DCRT_SHADERS="\"$root/framegen/crt/built\"" -Wall -Wextra -Werror -o "$root/dist/veyamuxd.elf" "$root/helper/veyamuxd.c" "$root/helper/imports.c" "$root/helper/room.c" "$root/helper/director.c" "$root/helper/frames.c" "$root/helper/shaders.c" "$root/helper/panel.c" "$root/helper/fgng/gpu/ng_gpu_words.c" "$root/framegen/veyamux/plan.c" "$work/hook.o" "$work/shell.o" "$work/more.o" -lSceSystemService -lSceUserService
"$sdk/bin/prospero-strip" --strip-debug "$root/dist/veyamuxd.elf" 2>/dev/null || true
ls -l "$root/dist/veyamuxd.elf"
