/* Pandory DX: the part of BCrypt the importer uses (SHA-1, SHA-256, random bytes), implemented here. */
#ifndef PANDORY_BCRYPT_SHIM_H
#define PANDORY_BCRYPT_SHIM_H
#include <windows.h>

#define BCRYPT_SHA1_ALGORITHM L"SHA1"
#define BCRYPT_SHA256_ALGORITHM L"SHA256"
#define BCRYPT_HASH_LENGTH L"HashDigestLength"
#define BCRYPT_USE_SYSTEM_PREFERRED_RNG 2

typedef struct PdxHashState {
    int sha256;
    uint32_t h[8];
    uint64_t length;
    uint8_t block[64];
    unsigned used;
} PdxHashState;
typedef struct { int sha256; } PdxAlg;
typedef PdxAlg *BCRYPT_ALG_HANDLE;
typedef PdxHashState *BCRYPT_HASH_HANDLE;

static inline uint32_t pdx_rotl(uint32_t x, unsigned n) { return x << n | x >> (32 - n); }
static inline uint32_t pdx_rotr(uint32_t x, unsigned n) { return x >> n | x << (32 - n); }

static inline void pdx_hash_block(PdxHashState *s, const uint8_t *p)
{
    uint32_t w[80];
    for (int i = 0; i < 16; ++i) w[i] = (uint32_t)p[4*i] << 24 | (uint32_t)p[4*i+1] << 16 | (uint32_t)p[4*i+2] << 8 | p[4*i+3];
    if (s->sha256) {
        static const uint32_t k[64] = {
            0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
            0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
            0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
            0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
            0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
            0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
            0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
            0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2};
        for (int i = 16; i < 64; ++i) {
            uint32_t s0 = pdx_rotr(w[i-15], 7) ^ pdx_rotr(w[i-15], 18) ^ w[i-15] >> 3;
            uint32_t s1 = pdx_rotr(w[i-2], 17) ^ pdx_rotr(w[i-2], 19) ^ w[i-2] >> 10;
            w[i] = w[i-16] + s0 + w[i-7] + s1;
        }
        uint32_t a = s->h[0], b = s->h[1], c = s->h[2], d = s->h[3], e = s->h[4], f = s->h[5], g = s->h[6], h = s->h[7];
        for (int i = 0; i < 64; ++i) {
            uint32_t t1 = h + (pdx_rotr(e, 6) ^ pdx_rotr(e, 11) ^ pdx_rotr(e, 25)) + ((e & f) ^ (~e & g)) + k[i] + w[i];
            uint32_t t2 = (pdx_rotr(a, 2) ^ pdx_rotr(a, 13) ^ pdx_rotr(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
            h = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
        }
        s->h[0] += a; s->h[1] += b; s->h[2] += c; s->h[3] += d; s->h[4] += e; s->h[5] += f; s->h[6] += g; s->h[7] += h;
    } else {
        for (int i = 16; i < 80; ++i) w[i] = pdx_rotl(w[i-3] ^ w[i-8] ^ w[i-14] ^ w[i-16], 1);
        uint32_t a = s->h[0], b = s->h[1], c = s->h[2], d = s->h[3], e = s->h[4];
        for (int i = 0; i < 80; ++i) {
            uint32_t f, k;
            if (i < 20) { f = (b & c) | (~b & d); k = 0x5a827999; }
            else if (i < 40) { f = b ^ c ^ d; k = 0x6ed9eba1; }
            else if (i < 60) { f = (b & c) | (b & d) | (c & d); k = 0x8f1bbcdc; }
            else { f = b ^ c ^ d; k = 0xca62c1d6; }
            uint32_t t = pdx_rotl(a, 5) + f + e + k + w[i];
            e = d; d = c; c = pdx_rotl(b, 30); b = a; a = t;
        }
        s->h[0] += a; s->h[1] += b; s->h[2] += c; s->h[3] += d; s->h[4] += e;
    }
}

static inline NTSTATUS BCryptOpenAlgorithmProvider(BCRYPT_ALG_HANDLE *out, LPCWSTR name, LPCWSTR impl, ULONG flags)
{
    (void)impl; (void)flags;
    PdxAlg *a = calloc(1, sizeof *a);
    if (!a) return -1;
    if (!wcscmp(name, BCRYPT_SHA256_ALGORITHM)) a->sha256 = 1;
    else if (wcscmp(name, BCRYPT_SHA1_ALGORITHM)) { free(a); return -1; }
    *out = a;
    return 0;
}
static inline NTSTATUS BCryptGetProperty(BCRYPT_ALG_HANDLE a, LPCWSTR property, PUCHAR out, ULONG size, ULONG *got, ULONG flags)
{
    (void)property; (void)flags;
    ULONG v = a->sha256 ? 32 : 20;
    if (size < sizeof v) return -1;
    memcpy(out, &v, sizeof v);
    if (got) *got = sizeof v;
    return 0;
}
static inline NTSTATUS BCryptCreateHash(BCRYPT_ALG_HANDLE a, BCRYPT_HASH_HANDLE *out, PUCHAR object, ULONG object_size,
                                        PUCHAR secret, ULONG secret_size, ULONG flags)
{
    (void)object; (void)object_size; (void)secret; (void)secret_size; (void)flags;
    PdxHashState *s = calloc(1, sizeof *s);
    if (!s) return -1;
    s->sha256 = a->sha256;
    if (s->sha256) {
        static const uint32_t init[8] = {0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19};
        memcpy(s->h, init, sizeof init);
    } else {
        static const uint32_t init[5] = {0x67452301,0xefcdab89,0x98badcfe,0x10325476,0xc3d2e1f0};
        memcpy(s->h, init, sizeof init);
    }
    *out = s;
    return 0;
}
static inline NTSTATUS BCryptHashData(BCRYPT_HASH_HANDLE s, PUCHAR data, ULONG size, ULONG flags)
{
    (void)flags;
    s->length += size;
    while (size) {
        if (!s->used && size >= 64) { pdx_hash_block(s, data); data += 64; size -= 64; continue; }
        unsigned n = 64 - s->used < size ? 64 - s->used : size;
        memcpy(s->block + s->used, data, n);
        s->used += n; data += n; size -= n;
        if (s->used == 64) { pdx_hash_block(s, s->block); s->used = 0; }
    }
    return 0;
}
static inline NTSTATUS BCryptFinishHash(BCRYPT_HASH_HANDLE s, PUCHAR out, ULONG size, ULONG flags)
{
    (void)flags;
    uint64_t bits = s->length * 8;
    uint8_t pad[72] = {0x80};
    unsigned fill = (s->used < 56 ? 56 : 120) - s->used;
    uint8_t tail[8];
    for (int i = 0; i < 8; ++i) tail[i] = (uint8_t)(bits >> (56 - 8 * i));
    uint64_t keep = s->length;
    BCryptHashData(s, pad, fill, 0);
    BCryptHashData(s, tail, 8, 0);
    s->length = keep;
    unsigned words = s->sha256 ? 8 : 5;
    if (size < words * 4) return -1;
    for (unsigned i = 0; i < words; ++i) {
        out[4*i] = (uint8_t)(s->h[i] >> 24); out[4*i+1] = (uint8_t)(s->h[i] >> 16);
        out[4*i+2] = (uint8_t)(s->h[i] >> 8); out[4*i+3] = (uint8_t)s->h[i];
    }
    return 0;
}
static inline NTSTATUS BCryptDestroyHash(BCRYPT_HASH_HANDLE s) { free(s); return 0; }
static inline NTSTATUS BCryptCloseAlgorithmProvider(BCRYPT_ALG_HANDLE a, ULONG flags) { (void)flags; free(a); return 0; }
static inline NTSTATUS BCryptGenRandom(void *alg, PUCHAR out, ULONG size, ULONG flags)
{
    (void)alg; (void)flags;
    int fd = open("/dev/urandom", O_RDONLY | O_CLOEXEC);
    if (fd < 0) return -1;
    ssize_t n = read(fd, out, size);
    close(fd);
    return n == (ssize_t)size ? 0 : -1;
}
#endif
