#!/usr/bin/env bash
# mbedTLS and libcurl for the installer: installer/net.sh ps5|pc -> .deps/net/<which>. The console's own HTTPS library refuses
# every connection a payload makes (0x8095f00c), so the installer brings its own.
set -euo pipefail
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd); which=${1:?ps5 or pc}; out=$root/.deps/net/$which; src=$root/.deps/net/src; jobs=$(nproc)
stamp=$(sha256sum "$0" | cut -c1-16); [[ -f $out/lib/libcurl.a && $(cat "$out/stamp" 2> /dev/null) == "$stamp" ]] && exit 0
mkdir -p "$src" "$out/include" "$out/lib"; cd "$src"
get() { [[ -f $1 ]] || curl -fsSL -o "$1" "$2"; echo "$3  $1" | sha256sum -c --quiet; }
get mbedtls.tar.bz2 https://github.com/Mbed-TLS/mbedtls/releases/download/mbedtls-3.6.4/mbedtls-3.6.4.tar.bz2 ec35b18a6c593cf98c3e30db8b98ff93e8940a8c4e690e66b41dfc011d678110
get curl.tar.xz https://github.com/curl/curl/releases/download/curl-8_16_0/curl-8.16.0.tar.xz 40c8cddbcb6cc6251c03dea423a472a6cea4037be654ba5cf5dec6eb2d22ff1d
work=$(mktemp -d); trap 'rm -r "$work"' EXIT; cd "$work"; tar xf "$src/mbedtls.tar.bz2"; tar xf "$src/curl.tar.xz"
extra=()
if [[ $which == ps5 ]]; then
    sdk=${PS5_PAYLOAD_SDK:?set PS5_PAYLOAD_SDK to the payload SDK}; export CC=$sdk/bin/prospero-clang AR=$sdk/bin/prospero-ar RANLIB=$sdk/bin/prospero-ranlib NM=$sdk/bin/prospero-nm
    extra=(--host=x86_64-pc-freebsd --disable-proxy)
else export CC=gcc AR=ar RANLIB=ranlib NM=nm; fi
# Several threads fetch at once: without its own locks its random numbers and keys get mixed up and connections fail now and then. DTLS-SRTP is for WebRTC.
printf '\n#define MBEDTLS_THREADING_C\n#define MBEDTLS_THREADING_PTHREAD\n#define MBEDTLS_SSL_DTLS_SRTP\n' > threads.h; cfg=mbedtls-3.6.4/include/mbedtls/mbedtls_config.h; cat threads.h >> "$cfg"
make -C mbedtls-3.6.4/library CC="$CC" AR="$AR" RANLIB="$RANLIB" CFLAGS=-Os static -j"$jobs" > "$out/mbedtls.log" 2>&1
cp -r mbedtls-3.6.4/include/. "$out/include"; cp mbedtls-3.6.4/library/lib*.a "$out/lib"
cd curl-8.16.0
# A title on the console may not use fcntl or ioctl on its sockets: SO_NBIO (0x1200) is the only way to make one not wait. A payload has the usual way.
sed -i 's/^int curlx_nonblock(curl_socket_t sockfd,.*/static int the_usual_way(curl_socket_t sockfd,/' lib/curlx/nonblock.c
cat >> lib/curlx/nonblock.c <<'C'

int curlx_nonblock(curl_socket_t sockfd, int nonblock)
{
  int on = nonblock ? 1 : 0;
  if(the_usual_way(sockfd, nonblock) == 0)
    return 0;
  return setsockopt(sockfd, SOL_SOCKET, 0x1200, (void *)&on, sizeof(on));
}
C
grep -q '^static int the_usual_way' lib/curlx/nonblock.c
CFLAGS=-Os LIBS=-lpthread ./configure "${extra[@]}" --prefix="$out" --enable-static --disable-shared --with-mbedtls="$out" --without-ca-bundle --without-ca-path --without-libpsl --without-zlib --without-brotli --without-zstd \
    --without-nghttp2 --without-libidn2 --without-libssh2 --disable-docs --disable-manual --disable-ftp --disable-file --disable-ldap --disable-ldaps --disable-rtsp --disable-dict --disable-telnet --disable-tftp --disable-pop3 \
    --disable-imap --disable-smb --disable-smtp --disable-gopher --disable-mqtt --disable-ipfs --disable-websockets --disable-ntlm --disable-unix-sockets > "$out/curl.log" 2>&1
make -C lib -j"$jobs" install >> "$out/curl.log" 2>&1; make -C include install >> "$out/curl.log" 2>&1
ls -l "$out/lib"/*.a
echo "$stamp" > "$out/stamp"
