/* What VeyAmux and its installer agree on while VeyAmux is updated from its own settings. One request a connection, 127.0.0.1 only:
 *   FOLLOW <0|1>   -> "<stage> <percent> <reason> <version>"; 1: test versions too
 * VeyAmux closes itself at VEYU_READY; the installer then puts the files in place and opens it again. */
#pragma once
#define VEYU_PORT 9272
enum { VEYU_CHECKING, VEYU_DOWNLOADING, VEYU_UNPACKING, VEYU_READY, VEYU_PLACING, VEYU_DONE, VEYU_NEWEST, VEYU_FAILED };
enum { VEYU_NO_REASON, VEYU_NO_NETWORK, VEYU_NO_PACKAGE, VEYU_BROKEN, VEYU_NO_ROOM, VEYU_OTHER, VEYU_NO_LOADER };
