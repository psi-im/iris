#!/usr/bin/env bash
# SPDX-License-Identifier: LGPL-2.1-or-later
# Compare exact production Features sources, independently of other Iris code.
# Usage: bash run.sh BASE_REF CANDIDATE_REF /path/to/caps.xml QT_MAJOR
set -euo pipefail
base=$1
candidate=$2
fixture=$(realpath "$3")
qt=$4
src=$(cd "$(dirname "$0")" && pwd)
repo=$(git rev-parse --show-toplevel)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
for label in baseline candidate; do
    if [[ "$label" == baseline ]]; then ref=$base; else ref=$candidate; fi
    dir="$work/$label"
    mkdir -p "$dir"
    cp "$src/bench.cpp" "$src/CMakeLists.txt" "$dir/"
    for name in xmpp_features.cpp xmpp_features.h; do
        git -C "$repo" show "$ref:src/xmpp/xmpp-im/$name" > "$dir/$name"
    done
    # Only the FT namespace constant is required from Jingle; the benchmark
    # never calls hasJingleFT(). The production Features files are unmodified.
    cat > "$dir/jingle-ft.h" <<'CPP'
#pragma once
#include <QString>
namespace XMPP::Jingle::FileTransfer { extern const QString NS; }
CPP
    printf '#pragma once\n' > "$dir/jingle.h"
    cat > "$dir/jingle-stub.cpp" <<'CPP'
#include "jingle-ft.h"
const QString XMPP::Jingle::FileTransfer::NS = QStringLiteral("urn:xmpp:jingle:apps:file-transfer:5");
CPP
    cmake -S "$dir" -B "$dir/build" -DCMAKE_BUILD_TYPE=Release -DQT_MAJOR="$qt"
    cmake --build "$dir/build" --parallel 2
done
echo "CPU: $(grep -m1 'model name' /proc/cpuinfo || true)"
echo "CPU count: $(nproc)"
echo "Baseline: $(git -C "$repo" rev-parse "$base")"
echo "Candidate: $(git -C "$repo" rev-parse "$candidate")"
for i in 1 2 3 4 5; do
    if (( i % 2 )); then labels=(baseline candidate); else labels=(candidate baseline); fi
    for label in "${labels[@]}"; do
        QT_HASH_SEED=0 "$work/$label/build/feature-bench" "$fixture" | tee -a "$work/$label.jsonl"
    done
done
python3 - "$work" <<'PY'
import json, statistics, sys
from pathlib import Path
work = Path(sys.argv[1])
for label in ("baseline", "candidate"):
    data = [json.loads(l) for l in (work / (label + ".jsonl")).read_text().splitlines()]
    result = {}
    for k in data[0]:
        vals = [x[k] for x in data]
        result[k] = statistics.median(vals) if isinstance(vals[0], (int, float)) else vals[0]
    print("MEDIAN", label, json.dumps(result, sort_keys=True))
PY
