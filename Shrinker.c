#include "Shrinker.h"

#include <stdint.h>
#include <string.h>

enum { HASH_BITS = 15, MIN_MATCH = 4, MAX_SIZE = 1 << 27 };

static inline uint64_t load64(const uint8_t *p) {
    uint64_t v;
    memcpy(&v, p, sizeof v);
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
    v = __builtin_bswap64(v);
#endif
    return v;
}

// Hash six bytes, but verify the four bytes required by the format.
static inline unsigned hash(uint64_t v) {
    return ((v << 16) * 11400714785074694791ULL) >> (64 - HASH_BITS);
}

static inline void remember(uint16_t *table, const uint8_t *src, unsigned pos) {
    table[hash(load64(src + pos))] = (uint16_t)pos;
}

static inline unsigned extend(const uint8_t *p, unsigned distance, unsigned limit) {
    unsigned n = 0;
    const uint8_t *match = p - distance;
#if defined(__GNUC__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
    while (n + 8 <= limit) {
        uint64_t diff = load64(p + n) ^ load64(match + n);
        if (diff) return n + (unsigned)__builtin_ctzll(diff) / 8;
        n += 8;
    }
#endif
    while (n < limit && p[n] == match[n]) ++n;
    return n;
}

static inline uint8_t *put_length(uint8_t *dst, unsigned n) {
    while (n >= 255) {
        *dst++ = 255;
        n -= 255;
    }
    *dst++ = (uint8_t)n;
    return dst;
}

int shrinker_compress(const void *in, void *out, int size) {
    if (size < 32 || size >= MAX_SIZE) return -1;
    const uint8_t *src = in;
    uint8_t *dst = out;
    uint16_t table[1 << HASH_BITS] = {0};
    unsigned anchor = 0, pos = 1, misses = 0;
    const unsigned capacity = (unsigned)size;
    const unsigned limit = capacity - 8;

    while (pos + MIN_MATCH < limit) {
        uint64_t word = load64(src + pos);
        unsigned slot = hash(word);
        // A wrapped position is still a candidate within the 64 KiB window.
        unsigned distance = (uint16_t)(pos - table[slot]);
        table[slot] = (uint16_t)pos;
        if (!distance || (uint32_t)load64(src + pos - distance) != (uint32_t)word) {
            // Increase the stride after each run of 64 misses.
            pos += 1 + (misses++ >> 6);
            continue;
        }
        misses = 0;
        unsigned lit = pos - anchor;
        unsigned extra = extend(src + pos + MIN_MATCH, distance, limit - pos - MIN_MATCH);
        unsigned off = distance - 1;
        // Reserve the header, length extensions and one fixed-width literal copy.
        unsigned space = capacity - (unsigned)(dst - (uint8_t *)out);
        if (space < lit + lit / 255 + extra / 255 + 12) return -1;
        unsigned token = (lit < 7 ? lit : 7) << 5;
        if (off > 255) token |= 0x10;
        *dst++ = (uint8_t)(token | (extra < 15 ? extra : 15));
        if (lit >= 7) dst = put_length(dst, lit - 7);
        if (extra >= 15) dst = put_length(dst, extra - 15);
        dst[0] = (uint8_t)off;
        dst[1] = (uint8_t)(off >> 8);
        dst += 1 + (off > 255);
        if (lit <= 8)
            memcpy(dst, src + anchor, 8);
        else
            memcpy(dst, src + anchor, lit);
        dst += lit;

        // Index both ends without scanning the whole match.
        for (unsigned i = 1; i < MIN_MATCH; ++i) remember(table, src, pos + i);
        pos += MIN_MATCH + extra;
        for (unsigned i = MIN_MATCH - 1; i; --i) remember(table, src, pos - i);
        anchor = pos;
    }

    // Leave at least eight literals for the original decoder's wide copies.
    unsigned tail = capacity - anchor;
    if (dst - (uint8_t *)out + tail + 4 + (tail - 7) / 255 >= size) return -1;
    *dst++ = 0xf0;
    dst = put_length(dst, tail - 7);
    *dst++ = 0xff;
    *dst++ = 0xff;
    memcpy(dst, src + anchor, tail);
    return (int)(dst - (uint8_t *)out + tail);
}

static inline int get_length(const uint8_t **src, const uint8_t *end, unsigned *len) {
    unsigned byte;
    do {
        if (*src == end || *len >= MAX_SIZE) return 0;
        byte = *(*src)++;
        *len += byte;
    } while (byte == 255);
    return 1;
}

static inline void copy_match(uint8_t *dst, unsigned distance, unsigned n) {
    const uint8_t *from = dst - distance;
    if (distance == 1) {
        memset(dst, *from, n);
    } else {
        // Each copy doubles the non-overlapping prefix available to the next.
        while (distance < n) {
            memcpy(dst, from, distance);
            dst += distance;
            n -= distance;
            distance *= 2;
        }
        memcpy(dst, from, n);
    }
}

static inline unsigned offset(const uint8_t *src, unsigned wide) {
    unsigned value = src[0] | ((unsigned)src[1] << 8);
    return wide ? value : value & 255;
}

// Two separate copies allow the second half to reuse the first at distance 8.
static inline void copy16(uint8_t *dst, const uint8_t *from) {
    memcpy(dst, from, 8);
    memcpy(dst + 8, from + 8, 8);
}

static inline int decode(const uint8_t *src, const uint8_t *end, uint8_t *out, int size) {
    if (size < 1 || size >= MAX_SIZE) return -1;
    uint8_t *dst = out;
    uint8_t *stop = out + size;
    for (;;) {
        if (src == end) return -1;
        unsigned token = *src++;
        unsigned lit = token >> 5;
        unsigned extra = token & 15;
        unsigned wide = (token >> 4) & 1;
        // No length extensions: at most 6 literals and 18 match bytes.
        if (lit != 7 && extra != 15 && stop - dst >= 24 && (!end || end - src >= 10)) {
            unsigned off = offset(src, wide);
            src += 1 + wide;
            memcpy(dst, src, 8);
            src += lit;
            dst += lit;
            if (off == 65535 || off >= (unsigned)(dst - out)) return -1;
            const uint8_t *from = dst - off - 1;
            if (off >= 7) {
                copy16(dst, from);
                memcpy(dst + 16, from + 16, 2);
            } else {
                copy_match(dst, off + 1, extra + MIN_MATCH);
            }
            dst += extra + MIN_MATCH;
            continue;
        }

        if (lit == 7 && !get_length(&src, end, &lit)) return -1;
        if (extra == 15 && !get_length(&src, end, &extra)) return -1;
        if ((end && (end - src < 2 || end - src < lit + 1 + wide)) || stop - dst < lit) return -1;
        unsigned off = offset(src, wide);
        src += 1 + wide;
        if (off == 65535) {
            if (stop - dst != lit || (end && end - src != lit)) return -1;
            memcpy(dst, src, lit);
            return size;
        }
        if (stop - dst < lit + extra + MIN_MATCH || off >= (unsigned)(dst - out) + lit) return -1;
        // Trusted streams from either encoder end with at least 12 bytes.
        if (lit <= 16 && stop - dst >= 16 && (end ? end - src >= 16 : lit >= 4))
            memcpy(dst, src, 16);
        else
            memcpy(dst, src, lit);
        src += lit;
        dst += lit;
        unsigned len = extra + MIN_MATCH;
        if (off >= 7 && stop - dst >= len + 15) {
            const uint8_t *from = dst - off - 1;
            unsigned i = 0;
            do {
                copy16(dst + i, from + i);
                i += 16;
            } while (i < len);
        } else {
            copy_match(dst, off + 1, len);
        }
        dst += len;
    }
}

int shrinker_decompress(const void *in, void *out, int size) { return decode(in, NULL, out, size); }

int shrinker_decompress_safe(const void *in, int compressed_size, void *out, int size) {
    if (compressed_size <= 0) return -1;
    return decode(in, (const uint8_t *)in + compressed_size, out, size);
}
