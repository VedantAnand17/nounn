// Detached crypto_sign_open adapted from public-domain TweetNaCl (see tweet_curve.h).
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "tweet_curve.h"
#include "tweet_sha512.h"

// Only accept a canonical, non-identity public key in the Ed25519 subgroup.
static int public_key(gf q[4], const u8 pk[32]) {
    static const u8 identity[32] = {1};
    u8 encoded[32];
    gf copy[4], multiple[4];
    if (unpackneg(q, pk)) return 0;
    pack(encoded, q);
    encoded[31] ^= 128; // unpackneg decodes -A.
    if (memcmp(encoded, pk, 32) || !memcmp(pk, identity, 32)) return 0;
    memcpy(copy, q, sizeof(copy));
    scalarmult(multiple, copy, L);
    pack(encoded, multiple);
    return !memcmp(encoded, identity, 32);
}

int32_t vx_update_verify(const u8 *pk, size_t pn, const u8 *msg, size_t n,
                         const u8 *sig, size_t sn) {
    if (pn != 32 || sn != 64 || n > 262144) return 0;

    // RFC 8032 section 5.1.7 requires S < L (little endian).
    int i = 31;
    while (i >= 0 && sig[32 + i] == L[i]) --i;
    if (i < 0 || sig[32 + i] > L[i]) return 0;
    gf p[4], q[4];
    if (!public_key(q, pk)) return 0;

    u8 h[64], t[32];
    u8 *input = malloc(n + 64);
    if (!input) return 0;
    memcpy(input, sig, 32);
    memcpy(input + 32, pk, 32);
    if (n) memcpy(input + 64, msg, n);
    crypto_hash(h, input, n + 64);
    free(input);
    reduce(h);
    scalarmult(p, q, h);
    scalarbase(q, sig + 32);
    add(p, q);
    pack(t, p);
    return crypto_verify_32(sig, t) == 0;
}
