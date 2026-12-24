// VeyAmux for PS5 - where a core finds the functions it asks for (imports.inc: cores/sdk/core-imports.py).
// Copyright (C) 2026 8BiTw0LF. SPDX-License-Identifier: GPL-3.0-or-later
#include <algorithm>
#include <cstring>
#include <iterator>

#include "imports.inc"

extern "C" void *ps5_core_import(const char *name) {
    const auto *end = std::end(core_imports);          // (sorted by name)
    const auto *i = std::lower_bound(std::begin(core_imports), end, name, [](const auto &a, const char *b) { return std::strcmp(a.name, b) < 0; });
    return i != end && std::strcmp(i->name, name) == 0 ? i->address : nullptr;
}
