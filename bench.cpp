#include "Shrinker.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <vector>

using Clock = std::chrono::steady_clock;
using Buffer = std::vector<unsigned char>;
#ifdef COMPARE_LZ4
constexpr int block_size = 1 << BLOCK_LOG;
constexpr int passes = 9;
#else
constexpr int block_size = 1 << 20;
constexpr int passes = 5;
#endif

struct Block {
    Buffer input;
    Buffer packed;
    int stored;
};

static int decompress(const Block &b, Buffer &output, int n) {
#ifdef COMPARE_LZ4
    return shrinker_decompress_safe(b.packed.data(), b.stored, output.data(), n);
#else
    return shrinker_decompress(b.packed.data(), output.data(), n);
#endif
}

int main(int argc, char **argv) {
    if (argc < 2) {
        std::fprintf(stderr, "Usage: %s file...\n", argv[0]);
        return 1;
    }

    std::vector<Block> blocks;
    size_t bytes = 0;
    for (int i = 1; i < argc; ++i) {
        auto file = std::fopen(argv[i], "rb");
        if (!file) {
            std::perror(argv[i]);
            return 1;
        }
        Buffer data(block_size);
        while (auto n = std::fread(data.data(), 1, data.size(), file)) {
            // Allow padding when benchmarking the original SVN implementation.
            blocks.push_back({Buffer(data.begin(), data.begin() + n), Buffer(n + n / 64 + 64), 0});
            bytes += n;
        }
        if (std::ferror(file)) return 1;
        std::fclose(file);
    }
    if (!bytes) return 1;

    Buffer output(block_size);
    std::vector<double> enc, dec;
    size_t packed = 0;
    for (int pass = 0; pass <= passes; ++pass) {
        auto start = Clock::now();
        for (auto &b : blocks) {
            int n = static_cast<int>(b.input.size());
            b.stored = shrinker_compress(b.input.data(), b.packed.data(), n);
            if (b.stored < 0) {
                std::memcpy(b.packed.data(), b.input.data(), n);
                b.stored = n;
            }
        }
        auto middle = Clock::now();
        for (auto &b : blocks) {
            int n = static_cast<int>(b.input.size());
            if (b.stored == n) {
                std::memcpy(output.data(), b.packed.data(), n);
            } else if (decompress(b, output, n) != n) {
                return 1;
            }
            if (!pass) {
                if (std::memcmp(output.data(), b.input.data(), n) != 0) return 1;
                packed += b.stored;
            }
        }
        auto end = Clock::now();
        if (pass) {
            enc.push_back(std::chrono::duration<double>(middle - start).count());
            dec.push_back(std::chrono::duration<double>(end - middle).count());
        }
    }
    std::sort(enc.begin(), enc.end());
    std::sort(dec.begin(), dec.end());
    std::printf("%zu -> %zu bytes, compress %.1f MB/s, decompress %.1f MB/s\n", bytes, packed,
                bytes / enc[enc.size() / 2] / 1e6, bytes / dec[dec.size() / 2] / 1e6);
}
