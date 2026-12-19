#!/usr/bin/env bash
# Copyright 2026 Tomas Mikalauskas
# SPDX-License-Identifier: Apache-2.0

set -euo pipefail

preset="${1:-linux-debug}"
case "$preset" in
    linux-debug|linux-release) ;;
    *)
        echo "Usage: bash $0 [linux-debug|linux-release]" >&2
        exit 2
        ;;
esac

repo_root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
cd "$repo_root"
cmake --preset "$preset"
echo "Generated the Ninja project in build/$preset."
