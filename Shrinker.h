#ifndef DATA_SHRINKER_H
#define DATA_SHRINKER_H

#ifdef __cplusplus
extern "C" {
#endif

// Input and output must not overlap. Output capacity must be at least size.
// Compresses 32 bytes to just under 128 MiB. Returns -1 if the block won't shrink
// or the size is unsupported. Store the input verbatim in that case.
int shrinker_compress(const void *in, void *out, int size);

// Decode a known-good block. Returns the original size on success.
// Use the bounded version below for files or any untrusted input.
int shrinker_decompress(const void *in, void *out, int size);

// Both sizes must be exact. Returns size on success, -1 on invalid input.
int shrinker_decompress_safe(const void *in, int compressed_size, void *out, int size);

#ifdef __cplusplus
}
#endif

#endif
