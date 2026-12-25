#!/usr/bin/env bash
# The installer: installer/build.sh -> VeyAmux-Installer.elf, which lies in the repository, ready to send.
#                installer/build.sh pc FILE -> the same program for this PC, for tests.
# PS5_PAYLOAD_SDK as in helper/build.sh. VEYAMUX_TESTS=1: takes test versions until people choose otherwise.
set -euo pipefail
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd); which=${1:-ps5}; cd "$root/installer"; ./net.sh "$which"; net=$root/.deps/net/$which
work=$(mktemp -d); trap 'rm -r "$work"' EXIT
mini="-DVEYI_TESTS=${VEYAMUX_TESTS:-0} -DMINIZ_NO_STDIO -DMINIZ_NO_TIME -DMINIZ_NO_ARCHIVE_WRITING_APIS -DMINIZ_NO_ZLIB_APIS"
python3 -c 'd = open("cacert.pem", "rb").read() + b"\0"; print("extern const unsigned char kCertificates[]; extern const unsigned long kCertificatesSize;\nconst unsigned char kCertificates[] = {" + ",".join(map(str, d)) + "};\nconst unsigned long kCertificatesSize = sizeof(kCertificates);")' > "$work/ca.c"
libs=("$net/lib/libcurl.a" "$net/lib/libmbedtls.a" "$net/lib/libmbedx509.a" "$net/lib/libmbedcrypto.a")
if [[ $which == pc ]]; then
    gcc -w -O1 $mini -c miniz/miniz.c -o "$work/miniz.o"
    gcc -std=gnu11 -Wall -Wextra -Werror -fsanitize=address,undefined -g $mini -DVEYI_HOST -DCURL_STATICLIB -I"$net/include" installer.c "$work/ca.c" "$work/miniz.o" "${libs[@]}" -lpthread -o "$2"; exit
fi
sdk=${PS5_PAYLOAD_SDK:?set PS5_PAYLOAD_SDK to the payload SDK}
"$sdk/bin/prospero-clang" -w -O2 $mini -c miniz/miniz.c -o "$work/miniz.o"
"$sdk/bin/prospero-clang" -std=c11 -D_DEFAULT_SOURCE -D__BSD_VISIBLE=1 -O2 -Wall -Wextra -Werror $mini -DCURL_STATICLIB -I"$net/include" -Wl,--wrap=getaddrinfo -o ../VeyAmux-Installer.elf \
    installer.c dns_ps5.c dns_packet.c "$work/ca.c" "$work/miniz.o" "${libs[@]}" -lSceSystemService -lSceUserService -lSceNet -lSceNetCtl
"$sdk/bin/prospero-strip" --strip-debug ../VeyAmux-Installer.elf 2>/dev/null || true
ls -l "$root/VeyAmux-Installer.elf"
