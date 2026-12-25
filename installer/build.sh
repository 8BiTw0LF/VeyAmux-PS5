#!/usr/bin/env bash
# The installer payload: installer/build.sh -> VeyAmux-Installer.elf, which lies in the repository, ready to send.
# PS5_PAYLOAD_SDK as in helper/build.sh.
set -euo pipefail
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd); sdk=${PS5_PAYLOAD_SDK:?set PS5_PAYLOAD_SDK to the payload SDK}; cd "$root/installer"
mini="-DMINIZ_NO_STDIO -DMINIZ_NO_TIME -DMINIZ_NO_ARCHIVE_WRITING_APIS -DMINIZ_NO_ZLIB_APIS"
work=$(mktemp -d); trap 'rm -r "$work"' EXIT
"$sdk/bin/prospero-clang" -w -O2 $mini -c miniz/miniz.c -o "$work/miniz.o"
"$sdk/bin/prospero-clang" -std=c11 -D_DEFAULT_SOURCE -D__BSD_VISIBLE=1 -O2 -Wall -Wextra -Werror $mini -o ../VeyAmux-Installer.elf installer.c "$work/miniz.o" -lSceSystemService -lSceNet -lSceSsl -lSceHttp2
"$sdk/bin/prospero-strip" --strip-debug ../VeyAmux-Installer.elf 2>/dev/null || true
ls -l ../VeyAmux-Installer.elf
