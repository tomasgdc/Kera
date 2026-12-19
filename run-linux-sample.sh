#!/usr/bin/env bash
# Copyright 2026 Tomas Mikalauskas
# SPDX-License-Identifier: Apache-2.0

set -euo pipefail

preset="linux-debug"
sample_index="5"
performance_smoke=0
smoke_frames=10

usage() {
    echo "Usage: bash $0 [--preset linux-debug|linux-release] [--sample-index N] [--performance-smoke] [--smoke-frames N]"
}

while (($#)); do
    case "$1" in
        --preset)
            (($# >= 2)) || { usage >&2; exit 2; }
            preset="$2"
            shift 2
            ;;
        --sample-index)
            (($# >= 2)) || { usage >&2; exit 2; }
            sample_index="$2"
            shift 2
            ;;
        --performance-smoke)
            performance_smoke=1
            shift
            ;;
        --smoke-frames)
            (($# >= 2)) || { usage >&2; exit 2; }
            smoke_frames="$2"
            shift 2
            ;;
        --help|-h)
            usage
            exit 0
            ;;
        *)
            echo "Unknown argument: $1" >&2
            usage >&2
            exit 2
            ;;
    esac
done

case "$preset" in
    linux-debug|linux-release) ;;
    *) echo "Unsupported preset: $preset" >&2; usage >&2; exit 2 ;;
esac

repo_root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
sample_exe="$repo_root/build/$preset/samples/kera_samples"
if [[ ! -x "$sample_exe" ]]; then
    echo "Missing sample executable: $sample_exe. Build first with: bash $repo_root/build-linux.sh $preset" >&2
    exit 1
fi

if ((performance_smoke)); then
    exec "$sample_exe" \
        --smoke-test \
        --smoke-frames "$smoke_frames" \
        --sample attachment-playground \
        --attachment-performance-smoke \
        --hide-stats-overlay \
        --hide-sample-ui
fi

exec "$sample_exe" --sample-index "$sample_index"
