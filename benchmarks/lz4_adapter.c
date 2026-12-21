#include "Shrinker.h"
#include "lz4.h"
#include <stdlib.h>

// The benchmark reserves LZ4_COMPRESSBOUND(size) bytes for both codecs.
int shrinker_compress(const void *in, void *out, int size) {
    int n = LZ4_compress_default(in, out, size, LZ4_COMPRESSBOUND(size));
    if (!n) abort();
    return n < size ? n : -1;
}

int shrinker_decompress_safe(const void *in, int stored, void *out, int size) {
    return LZ4_decompress_safe(in, out, stored, size) == size ? size : -1;
}
