#!/usr/bin/env bash
# What the cores are made from, as one number: ci/cores-key.sh. cores/prebuilt.txt names a package whose cores were built from it.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../cores"; { cat list.txt build.sh; find patches sdk system -type f | LC_ALL=C sort | xargs -d '\n' cat; } | sha256sum | cut -c1-64
