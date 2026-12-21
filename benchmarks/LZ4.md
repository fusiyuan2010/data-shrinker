# Data Shrinker vs LZ4

Data Shrinker produced smaller total payloads on all six sets. LZ4 decoded
faster on every set. On the two largest inputs, the faster compressor
depended on the independent block size.

## In-memory performance

Each cell gives **Data Shrinker / LZ4** at 1 MiB per block. Throughput uses
decimal MB of original input per second. The last column is the change in
stored bytes relative to LZ4. Headers are excluded.

| Input | Compress MB/s | Decompress MB/s | Stored bytes | Size change |
|---|---:|---:|---:|---:|
| enwik8 | 697.6 / 767.7 | 3129.8 / 5219.9 | 51,614,094 / 57,080,656 | −9.58% |
| Silesia | 981.9 / 1037.9 | 3970.8 / 6157.5 | 92,938,320 / 100,469,184 | −7.50% |
| Calgary | 824.9 / 877.8 | 3540.9 / 5514.8 | 1,468,371 / 1,618,322 | −9.27% |
| Canterbury | 922.3 / 925.4 | 4365.1 / 5565.0 | 1,110,429 / 1,223,017 | −9.21% |
| Canterbury Large | 731.2 / 708.7 | 3376.3 / 3856.2 | 4,844,095 / 5,762,960 | −15.94% |
| Snappy subset | 1504.7 / 1653.6 | 4965.5 / 7362.6 | 678,032 / 733,957 | −7.62% |

Canterbury compression was effectively tied. Reversing the order gave
918.2 / 906.7 MB/s. Data Shrinker held a small lead on Canterbury Large
in both orders.

## Block size

The 64 KiB compression lead persisted when the order was reversed. That
second run gave 726.6 / 614.3 MB/s on enwik8 and 1000.4 / 903.0 MB/s on
Silesia. Both codecs start fresh at every block boundary.

| Input | Block | Compress MB/s | Decompress MB/s | Stored bytes |
|---|---:|---:|---:|---:|
| enwik8 | 64 KiB | 732.3 / 615.3 | 2915.5 / 4001.2 | 55,568,065 / 56,612,037 |
| enwik8 | 4 MiB | 695.6 / 760.1 | 3140.5 / 5220.8 | 51,411,906 / 57,003,901 |
| Silesia | 64 KiB | 1000.1 / 901.0 | 3862.9 / 4850.9 | 98,455,501 / 101,695,504 |
| Silesia | 4 MiB | 977.2 / 1035.6 | 3982.1 / 6158.3 | 92,682,945 / 100,344,243 |

## File-to-file timing

Both codecs used the same file driver, 1 MiB blocks and 16 bytes of framing
per block. The LZ4 payloads use this project's container, so the sizes and
times here apply to that container and exclude the standard LZ4 frame format.
Each phase includes process startup, reads, writes and close with a warm
filesystem cache. Each Silesia pass sums the times for 12 separate files.
The driver alternated codec order and took the median of nine passes after
one warm-up.

| Input | Compress ms | Decompress ms | Archive bytes |
|---|---:|---:|---:|
| enwik8 | 156.5 / 144.4 | 45.4 / 32.9 | 51,615,630 / 57,082,192 |
| Silesia | 261.3 / 251.3 | 101.9 / 83.7 | 92,941,632 / 100,472,496 |

Both codecs passed byte comparisons on enwik8 and all 47 public corpus
entries. Of those 47, Data Shrinker produced 41 smaller files, 5 larger
files and one tie. See the [per-file archive sizes](lz4-files.csv) and
[corpus descriptions](../README.md#local-results).

## Method

- Single thread on macOS arm64, Apple Clang 21, C11 and C++17, `-O3`.
  Both codec objects were compiled from source with identical flags.
- [LZ4 v1.11.1](https://github.com/lz4/lz4/releases/tag/v1.11.1) used
  `LZ4_compress_default` with `LZ4_COMPRESSBOUND(n)` bytes of capacity and
  `LZ4_decompress_safe`. Data Shrinker used `shrinker_compress` and
  `shrinker_decompress_safe` for both tests. The earlier SVN comparison
  in the README used the three-argument decoder.
- The in-memory test used the same [driver](../bench.cpp) for both codecs
  with the bounded decode call and nine timed passes instead of five.
  It verified output on the warm-up pass and reported median throughput.
  Both paths stored raw bytes if compression failed to shrink a block.
- The [file driver](../test.cpp) used a buffer large enough for the LZ4
  compression bound in both builds. The codec was selected at link time.
  The commands below rebuild the same comparison from source.

## Reproduce

From the repository root, point the script at an unpacked LZ4 source tree.
It builds both codecs with the same flags in a temporary directory and
checks the decoded bytes. Only the benchmark needs LZ4.

```sh
git clone --depth 1 --branch v1.11.1 https://github.com/lz4/lz4.git ../lz4
sh benchmarks/compare.sh ../lz4 enwik8
sh benchmarks/compare.sh ../lz4 /path/to/Silesia/*
BLOCK_LOG=16 sh benchmarks/compare.sh ../lz4 enwik8
BLOCK_LOG=22 sh benchmarks/compare.sh ../lz4 enwik8
```

The default block size is 2^20 bytes. The 64 KiB and 4 MiB runs only
measure in-memory throughput. For 1 MiB blocks the script also runs the
file benchmark, alternating codec order after each pass. File timings
depend on filesystem caching and process startup costs.
