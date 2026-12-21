#!/bin/sh
set -eu

if [ "$#" -lt 2 ]; then
    echo "Usage: sh benchmarks/compare.sh path/to/lz4 file..." >&2
    exit 1
fi
lib="$1/lib"
shift
bits=${BLOCK_LOG:-20}
dir=$(mktemp -d)
trap 'rm -rf "$dir"' EXIT

cc -O3 -std=c11 -c Shrinker.c -o "$dir/ds.o"
cc -O3 -std=c11 -c "$lib/lz4.c" -o "$dir/lz4.o"
cc -O3 -std=c11 -I. -I"$lib" -c benchmarks/lz4_adapter.c -o "$dir/adapter.o"

build() {
    c++ -O3 -std=c++17 -DCOMPARE_LZ4 -DBLOCK_LOG="$bits" -I"$lib" -c "$1" -o "$dir/driver.o"
    c++ "$dir/driver.o" "$dir/ds.o" -o "$dir/ds"
    c++ "$dir/driver.o" "$dir/adapter.o" "$dir/lz4.o" -o "$dir/lz4"
}

build bench.cpp
printf 'Data Shrinker  '
"$dir/ds" "$@"
printf 'LZ4            '
"$dir/lz4" "$@"

if [ "$bits" = 20 ]; then
    build test.cpp
    python3 benchmarks/files.py "$dir" "$@"
fi
