#!/usr/bin/env python3
"""The functions a libretro core may use, as a table in the title: app/core/imports.inc.

    cores/sdk/core-imports.py SDK CORE.so...

A core has no libraries of its own: every function it does not have itself is looked up here when it is loaded. The table holds
what the given cores need, and beyond them the C library's, the maths', the threads' and C++'s, so that cores other people build
find theirs too. The names on the right of ALIASES are the platform layer's, for what the console's own library lacks or refuses
to a title (from PS5_RetroArch's tools/core-imports.py, Copyright (C) 2026 Mihawk, GPL-3.0-or-later).
"""
from pathlib import Path
import json, re, subprocess, sys

ALIASES = {
    # app/core/extra.cpp
    '___runetype': 'ps5_core_runetype', '___tolower': 'ps5_core_tolower', '___toupper': 'ps5_core_toupper', '__getCurrentRuneLocale': 'ps5_core_runes',
    'exit': 'ps5_core_exit', '_exit': 'ps5_core_exit', '_Exit': 'ps5_core_exit', 'abort': 'ps5_core_abort',
    'posix_fadvise': 'ps5_core_posix_fadvise', 'pthread_cancel': 'ps5_core_pthread_cancel', 'system': 'ps5_core_system', 'shm_open': 'ps5_core_shm_open', 'shm_unlink': 'ps5_core_shm_unlink',
    'ps5_memory_pressure': 'ps5_core_memory_pressure', 'ps5_memory_report': 'ps5_core_memory_report',
    'opendir': 'ps5_opendir', 'readdir': 'ps5_readdir', 'closedir': 'ps5_closedir', 'dirfd': 'ps5_dirfd', 'fdopendir': 'ps5_fdopendir', 'openat': 'ps5_openat', 'unlinkat': 'ps5_unlinkat', 'fchmodat': 'ps5_fchmodat', 'fstatat': 'ps5_fstatat', 'mkdirat': 'ps5_mkdirat', 'renameat': 'ps5_renameat', 'utimensat': 'ps5_utimensat', 'futimens': 'ps5_futimens', 'clock_nanosleep': 'ps5_clock_nanosleep', 'arc4random_buf': 'ps5_arc4random_buf', 'arc4random_uniform': 'ps5_arc4random_uniform', 'fstatvfs': 'ps5_fstatvfs', 'localtime_r': 'ps5_localtime_r', 'rewinddir': 'ps5_rewinddir', 'pthread_create': 'ps5_core_pthread_create', 'pthread_key_create': 'ps5_core_pthread_key_create', 'pthread_key_delete': 'ps5_core_pthread_key_delete', 'pthread_getspecific': 'ps5_core_pthread_getspecific', 'pthread_setspecific': 'ps5_core_pthread_setspecific', 'arc4random': 'ps5_arc4random', 'statvfs': 'ps5_statvfs', 'strcasestr': 'ps5_strcasestr', 'memccpy': 'ps5_memccpy', 'times': 'ps5_times', 'sockatmark': 'ps5_sockatmark', 'getpwuid': 'ps5_getpwuid', 'gethostbyaddr': 'ps5_gethostbyaddr', 'gethostbyname': 'ps5_gethostbyname', 'getnameinfo': 'ps5_getnameinfo', 'gai_strerror': 'ps5_gai_strerror', 'getcwd': 'ps5_getcwd', 'tmpfile': 'ps5_tmpfile', 'if_nametoindex': 'ps5_if_nametoindex', 'if_indextoname': 'ps5_if_indextoname', 'mkstemp': 'ps5_mkstemp', 'isatty': 'ps5_isatty', 'link': 'ps5_link', 'symlink': 'ps5_symlink', 'readlink': 'ps5_readlink', 'fchown': 'ps5_fchown', 'accept4': 'ps5_accept4', 'getpagesizes': 'ps5_getpagesizes', 'pthread_getaffinity_np': 'ps5_pthread_getaffinity_np', 'pthread_setaffinity_np': 'ps5_pthread_setaffinity_np', 'sysconf': 'ps5_sysconf', 'pthread_exit': 'ps5_pthread_exit', 'syscall': 'ps5_syscall', 'getpwnam_r': 'ps5_getpwnam_r', 'posix_madvise': 'ps5_posix_madvise', 'strsignal': 'ps5_strsignal', 'statfs': 'ps5_statfs', 'fstatfs': 'ps5_fstatfs', 'umask': 'ps5_umask', 'fork': 'ps5_fork', 'setsid': 'ps5_setsid', 'wait4': 'ps5_wait4', 'dlopen': 'ps5_cores_dlopen', 'dlsym': 'ps5_cores_dlsym', 'dlclose': 'ps5_cores_dlclose', 'dlerror': 'ps5_cores_dlerror', 'realpath': 'ps5_realpath', 'strdup': 'ps5_core_strdup' }
root = Path(__file__).resolve().parents[2]


def names(files, *flags):
    out = subprocess.run([str(sdk/'bin/llvm-nm'), *flags, *map(str, files)], capture_output=True, text=True).stdout
    return {f[-1].split('@')[0]: f[-2] for f in (l.split() for l in out.splitlines()) if len(f) >= 2 and len(f[-2]) == 1}


sdk = Path(sys.argv[1]); cores = [Path(p) for p in sys.argv[2:]]; lib = sdk/'target/lib'
# (a title loads neither of these two: what only they have is null on the console)
console = names([p for p in lib.glob('*.so') if p.name in ('libSceLibcInternal.so', 'libkernel_web.so', 'libkernel.so', 'libSceNet.so')], '-D', '--defined-only')
builtins = Path(subprocess.run(['clang-18', '--print-resource-dir'], capture_output=True, text=True).stdout.strip())/'lib/linux/libclang_rt.builtins-x86_64.a'
own = names([lib/'libc++.a', lib/'libc++abi.a', lib/'libunwind.a', lib/'libps5platform.a', builtins], '--defined-only')
own = {n: k for n, k in own.items() if k in 'TWVDBR'}
wanted = {}
for core in cores:
    for n, k in names([core], '-D', '--undefined-only').items():
        if k not in 'wv': wanted.setdefault(n, []).append(core.name)
for report in json.loads((root/'cores/sdk/known-imports.json').read_text()): wanted.setdefault(report, [])
host = subprocess.run('nm -D --defined-only /lib/x86_64-linux-gnu/libc.so.6 /lib/x86_64-linux-gnu/libm.so.6', shell=True, capture_output=True, text=True).stdout
for l in host.splitlines():
    f = l.split(); n = f[-1].split('@')[0] if len(f) == 3 else ''
    if re.fullmatch(r'[a-z][a-z0-9_]*', n) and f[1] in 'TWi' and (n in console or n in ALIASES): wanted.setdefault(n, [])
for n in own:
    if n.startswith('ps5_') and own[n] == 'T': wanted.setdefault(n, [])      # (the platform layer itself: JIT memory and the like)
    if re.match(r'(_ZNK?St3__1|_ZTVNSt3__1|_ZT[IS]NSt3__1|_ZTVN10__cxxabiv1|_ZT[ISV]St|_ZNK?St|__cxa_|_Unwind_|_Z(n|d)[wal])', n) and '__fs' not in n: wanted.setdefault(n, [])
rows, missing = [], []
for n in sorted(wanted):
    target = ALIASES.get(n) or (n if n in console or n in own else 'ps5_' + n)
    if n in ('_GLOBAL_OFFSET_TABLE_', '__dso_handle') or not re.fullmatch(r'\w+', n): continue
    if target in console or target in own or target.startswith('ps5_core') : rows.append((n, target))
    elif wanted[n]: missing.append(f"{n} ({', '.join(wanted[n][:3])})")
lines = ['// Generated by cores/sdk/core-imports.py; never edit.']
lines += [f'extern "C" char core_import_{i}[] asm("{t}");' for i, (n, t) in enumerate(rows)]
lines += ['static const struct { const char *name; void *address; } core_imports[] = {'] + [f'    {{ "{n}", core_import_{i} }},' for i, (n, t) in enumerate(rows)] + ['};']
# (a core that is not built here still needs its functions: nothing leaves the table by itself, see known-imports.json)
table = root/'app/core/imports.inc'
left = sorted(set(re.findall(r'\{ "(\w+)"', table.read_text()))-{n for n, _ in rows}) if table.exists() else []
if left: sys.exit('these would leave the table; add them to known-imports.json: ' + ', '.join(left))
table.write_text('\n'.join(lines) + '\n')
print(f'{len(rows)} functions for the cores')
if missing: sys.exit('NOT FOUND on the console: ' + '; '.join(missing))
