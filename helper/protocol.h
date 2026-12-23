/* What VeyAmux and its helper agree on. One request a connection, on 127.0.0.1 only:
 *   HELLO          -> "OK 0 veyamuxd <version>"
 *   LIST           -> "OK <bytes>", then a line a game: "<title id> \t <name> \t <picture bytes>"
 *   ICON <id>      -> "OK <bytes>", then the PNG
 *   LAUNCH <id>    -> "OK 0": the game starts as soon as VeyAmux has closed itself
 * An error is "ERR <why>". */
#pragma once
#define VEYD_PORT 9271
#define VEYD_TITLE 9u
#define VEYD_LOADER_PORT 9021   /* the console's ELF loader */
#define VEYD_SELF "PPSA99271"
#define VEYD_VERSION "0.1"
#define VEYD_MAX_BODY (16u * 1024u * 1024u)
