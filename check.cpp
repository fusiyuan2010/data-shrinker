#include "Shrinker.h"

#include <cassert>
#include <cstdint>
#include <random>
#include <vector>

using Bytes = std::vector<uint8_t>;

static void check(const Bytes &input) {
    int n = static_cast<int>(input.size());
    Bytes packed(n), out(n);
    int len = shrinker_compress(input.data(), packed.data(), n);
    if (len == -1) return;
    assert(len > 0 && len < n);
    Bytes exact(packed.begin(), packed.begin() + len);
    assert(shrinker_decompress(exact.data(), out.data(), n) == n && input == out);
    out.assign(n, 0);
    assert(shrinker_decompress_safe(exact.data(), len, out.data(), n) == n && input == out);
    assert(shrinker_decompress_safe(exact.data(), len, out.data(), n - 1) == -1);
    for (int cut = 0; cut < len; cut += 1 + len / 16) {
        Bytes truncated(exact.begin(), exact.begin() + cut);
        assert(shrinker_decompress_safe(truncated.data(), cut, out.data(), n) == -1);
    }
    exact.push_back(0);
    assert(shrinker_decompress_safe(exact.data(), len + 1, out.data(), n) == -1);
}

int main() {
    std::mt19937 rng(42);
    for (int n = 0; n <= 1024; ++n) {
        check(Bytes(n, 0xff));
        Bytes data(n);
        for (auto &v : data) v = rng();
        check(data);
    }
    for (int period : {1, 2, 3, 7, 8, 15, 16, 255, 256, 257, 65535, 65536}) {
        Bytes data(1 << 20);
        for (int i = 0; i < period; ++i) data[i] = rng();
        for (size_t i = period; i < data.size(); ++i) data[i] = data[i - period];
        check(data);
    }
    for (int i = 0; i < 500; ++i) {
        Bytes data(32 + rng() % 65536);
        int mask = (1 << (i % 9)) - 1;
        for (auto &v : data) v = rng() & mask;
        check(data);
    }

    // A small initial saving can be erased by the length bytes of a long tail.
    Bytes mixed(1 << 20);
    for (size_t i = 64; i < mixed.size(); ++i) mixed[i] = rng();
    check(mixed);

    // One short match at distance one, then a literal tail.
    Bytes packed = {0x20, 0, 'a', 0x30, 0xff, 0xff, 'b'};
    Bytes out(6);
    assert(shrinker_decompress_safe(packed.data(), 7, out.data(), 6) == 6);
    assert(out == Bytes({'a', 'a', 'a', 'a', 'a', 'b'}));
    packed[1] = 1;
    assert(shrinker_decompress_safe(packed.data(), 7, out.data(), 6) == -1);
    Bytes repeated(1024), encoded(1024);
    assert(shrinker_compress(repeated.data(), encoded.data(), 1024) > 0);
}
