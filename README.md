# Data Shrinker

I wrote Data Shrinker in 2012 as a toy project to see how close I could get
to [LZ4](https://github.com/lz4/lz4) with a couple hundred lines of C.
My [original benchmark](https://code.google.com/archive/p/data-shrinker/)
ran on a Pentium Dual-Core T4200 with 2 GB of RAM.

More than a decade later, I dug the code out of Google Code and revived it
with help from AI. I kept the block format, sped up the match finder and
decoder, and added a bounded decoder and round-trip tests. Data Shrinker
uses its own LZ77 format. LZ4 tools can't read its blocks.

## How does it compare with LZ4 today?

One thread on macOS arm64, independent 1 MiB blocks, in memory. Both codecs
use their bounded decoders. Smaller payloads and higher throughput are better.

| Input | Codec | Payload (bytes) | Compress (MB/s) | Decompress (MB/s) |
|---|---|---:|---:|---:|
| enwik8 | Data Shrinker | **51,614,094** | 697.6 | 3,129.8 |
| enwik8 | LZ4 1.11.1 | 57,080,656 | **767.7** | **5,219.9** |
| Silesia | Data Shrinker | **92,938,320** | 981.9 | 3,970.8 |
| Silesia | LZ4 1.11.1 | 100,469,184 | **1,037.9** | **6,157.5** |

Data Shrinker saved **9.6%** on enwik8 and **7.5%** on Silesia relative
to LZ4. LZ4 compressed and decompressed both faster. At 64 KiB per block,
Data Shrinker pulled ahead on compression speed for both inputs, while
LZ4 kept its lead on decompression.

[Full results and reproduction steps](benchmarks/LZ4.md) ·
[Per-file sizes](benchmarks/lz4-files.csv) ·
[Original vs. revived codec](#local-results)

## Build and use

The library needs C11. The file demo, tests and benchmark use C++17.

```sh
make
./shrinker c input.bin packed.ds
./shrinker d packed.ds restored.bin
cmp input.bin restored.bin
make test
make bench
./bench enwik8
./bench /path/to/Silesia/*
```

The demo writes independent 1 MiB blocks. Each has two native-endian 64-bit
lengths (stored, original), followed by the payload. Equal lengths mean raw
data. The format has no checksum or file-wide length. A valid-looking bit
flip or a missing whole block at the end can go undetected.

For the [C API](Shrinker.h), use separate buffers. Give the encoder as much
output space as input. Store the original block if compression returns -1.
Use `shrinker_decompress_safe` with both lengths when decoding files.
The original three-argument decoder requires a complete, trusted block from
the encoder. It has no compressed length to validate.

## Implementation

- The encoder hashes six bytes and checks at least four before extending
  the match. A 64 KiB table on the stack stores positions modulo 65536.
  It indexes both ends of a match and increases the search stride after
  consecutive misses.
- Match extension compares eight bytes at a time on little-endian GCC and
  Clang targets. Every output write fits inside the caller's buffer, including
  length extensions on blocks that fail to shrink.
- The decoder handles short tokens with fixed-size copies when there is
  room. Overlapping matches reuse bytes already decoded. The file demo
  checks both input and output bounds.

## Local results

The first commit preserves trunk at SVN r9 from the
[Google Code source archive](https://storage.googleapis.com/google-code-archive-source/v2/code.google.com/data-shrinker/source-archive.zip).
The [project record](https://storage.googleapis.com/google-code-archive/v2/code.google.com/data-shrinker/project.json)
lists the original license as BSD. The SVN snapshot credits
`csaba.kertesz` with the last change to `Shrinker.c` in 2014.

Apple Clang 21, macOS arm64, one thread, `-O3`, 1 MiB blocks. Each pair runs
from SVN r9 to the current code. The same in-memory driver checks a warm-up
pass and reports median throughput over five timed passes. MB/s uses original
bytes and decimal MB. Raw block copies are included. File I/O and headers
are excluded. Both builds use the original three-argument decode API here.

| Input | Compression MB/s | Decompression MB/s | Stored bytes | Change |
|---|---:|---:|---:|---:|
| enwik8 | 448.2 → 691.5 | 2217.9 → 3105.4 | 51,656,981 → 51,614,094 | −0.08% |
| Silesia (12 files) | 634.2 → 970.6 | 2633.6 → 3888.1 | 93,486,058 → 92,938,320 | −0.59% |
| Calgary (14) | 509.0 → 828.7 | 2356.2 → 3533.4 | 1,486,490 → 1,468,371 | −1.22% |
| Canterbury (11) | 672.2 → 912.8 | 2782.8 → 4266.0 | 1,152,247 → 1,110,429 | −3.63% |
| Canterbury Large (3) | 476.6 → 732.1 | 1699.8 → 3387.7 | 5,566,165 → 4,844,095 | −12.97% |
| Snappy subset (7) | 869.3 → 1490.5 | 3302.0 → 4890.6 | 682,153 → 678,032 | −0.60% |

The longer hash favors speed and misses some short repeats. Across the 47
public corpus entries, 29 files shrank, 17 grew and one stayed the same.
The largest increase was Silesia's `x-ray` (+9.53%). Both versions decoded
each other's archives byte-for-byte on these files and enwik8.

The file demo uses the bounded decoder. Times below include process startup,
file I/O and close, with a warm filesystem cache. Each time is the median
of seven runs alternating version order after warm-up. The Silesia run
processes each file separately and sums the 12 times per pass.

| Input | Compression ms | Decompression ms | Archive bytes including headers |
|---|---:|---:|---:|
| enwik8 | 238.2 → 156.2 | 59.2 → 45.1 | 51,658,517 → 51,615,630 |
| Silesia | 380.2 → 262.0 | 128.7 → 102.2 | 93,489,370 → 92,941,632 |

The [Silesia corpus](https://sun.aei.polsl.pl/~sdeor/index.php?page=silesia)
uses the original 12 files. Other sets use the
[Canterbury collection](https://corpus.canterbury.ac.nz/descriptions/) and
[seven Snappy samples](https://github.com/zlib-ng/corpora/tree/fd01e05b0e8d1736e7178427297f3790402d4bf4).
The Large set contains E.coli, bible.txt and world192.txt.

To repeat the in-memory comparison from the repository root, build the
original codec in a temporary directory and link it to the same driver.

```sh
make bench
base=$(mktemp -d)
git show f764c22:Shrinker.c > "$base/Shrinker.c"
git show f764c22:Shrinker.h > "$base/Shrinker.h"
cc -std=c11 -O3 -c "$base/Shrinker.c" -o "$base/old.o"
c++ bench.o "$base/old.o" -o "$base/bench-old"
"$base/bench-old" enwik8
./bench enwik8
```
