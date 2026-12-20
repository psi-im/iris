#!/usr/bin/env bash
# Test-only build of benchmark executables for local/private datasets.
set -euo pipefail
base=$1
numeric=$2
pointers=$3
qt=$4
output=$(realpath -m "$5")
mkdir -p "$output"
src=$(cd "$(dirname "$0")/benchmarks/features" && pwd)
repo=$(git rev-parse --show-toplevel)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
for label in baseline numeric pointers; do
    case "$label" in
        baseline) ref=$base ;;
        numeric) ref=$numeric ;;
        pointers) ref=$pointers ;;
    esac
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
    cp "$dir/build/feature-bench" "$output/$label"
done

(cd "$output"; sha256sum baseline numeric pointers > SHA256SUMS; cat SHA256SUMS)
