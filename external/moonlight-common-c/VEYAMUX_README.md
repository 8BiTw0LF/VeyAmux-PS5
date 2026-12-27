# moonlight-common-c (Moonlight streaming)

The streaming protocol library of Moonlight (https://github.com/moonlight-stream/moonlight-common-c, commit
ff760406382ab819c1d371e954ac6a3de4f9984a), built into VeyAmux by `ps5/CMakeLists.txt` and used by `app/live/moonlight.cpp`
to stream from a Sunshine (or GeForce Experience) host. Licence: **GPL-3.0** (`LICENSE.txt`).

What is here. Unchanged but for the parts under `VEY_PS5` (a title on the console has no getaddrinfo or pthread_setname_np, and only SO_NBIO makes
its sockets not wait; its compiler leaves out AVX-512 and GFNI, which its processor has not):
- `src`: the library
- `enet` (the .c files, `include`): https://github.com/cgutman/enet commit dc2b340ad5014bdda041b331a118410569475e04, MIT (`enet/LICENSE`)
- `nanors` (`rs.c`, `rs.h`, `deps/obl`): https://github.com/sleepybishop/nanors commit a9b1636f9c98dbfdd0daeaf6982ccd24d1c30f29, MIT (`nanors/LICENSE`)

Pairing, the app list and starting an app (Moonlight's HTTP API) are VeyAmux's own code in `app/live/moonlight.cpp`, written
after moonlight-qt's NvHTTP and NvPairingManager (GPL-3.0).
