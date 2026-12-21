#include "Shrinker.h"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <vector>

constexpr int block_size = 1 << 20;

#ifdef COMPARE_LZ4
#include <lz4.h>
constexpr int capacity = LZ4_COMPRESSBOUND(block_size);
#else
constexpr int capacity = block_size;
#endif

static bool process(FILE *in, FILE *out, bool compress) {
    std::vector<char> src(block_size), dst(capacity);
    // The original demo writes two native 64-bit lengths per block.
    std::uint64_t header[2];
    auto &[stored, original] = header;
    for (;;) {
        const char *data = src.data();
        if (compress) {
            original = std::fread(src.data(), 1, block_size, in);
            if (!original) return !std::ferror(in);
            int n = shrinker_compress(src.data(), dst.data(), static_cast<int>(original));
            stored = n < 0 ? original : n;
            if (n > 0) data = dst.data();
            if (std::fwrite(header, 1, sizeof header, out) != sizeof header) return false;
        } else {
            auto count = std::fread(header, 1, sizeof header, in);
            if (!count) return !std::ferror(in);
            if (count != sizeof header || !stored || stored > original || original > block_size)
                return false;
            if (std::fread(src.data(), 1, stored, in) != stored) return false;
            if (stored != original) {
                int n = shrinker_decompress_safe(src.data(), static_cast<int>(stored), dst.data(),
                                                 static_cast<int>(original));
                if (n < 0) return false;
                data = dst.data();
            }
        }
        auto len = compress ? stored : original;
        if (std::fwrite(data, 1, len, out) != len) return false;
    }
}

int main(int argc, char **argv) {
    if (argc != 4 || std::strlen(argv[1]) != 1 || !std::strchr("cCdD", *argv[1])) {
        std::fprintf(stderr, "Usage: %s c|d input output\n", argv[0]);
        return 1;
    }
    std::error_code error;
    if (std::filesystem::equivalent(argv[2], argv[3], error)) {
        std::fprintf(stderr, "Input and output are the same file.\n");
        return 1;
    }
    FILE *in = std::fopen(argv[2], "rb");
    FILE *out = in ? std::fopen(argv[3], "wb") : nullptr;
    if (!out) {
        std::perror(in ? argv[3] : argv[2]);
        if (in) std::fclose(in);
        return 1;
    }
    bool ok = process(in, out, *argv[1] == 'c' || *argv[1] == 'C');
    std::fclose(in);
    if (std::fclose(out) || !ok) {
        std::fprintf(stderr, "Invalid archive or file I/O error.\n");
        return 1;
    }
    return 0;
}
