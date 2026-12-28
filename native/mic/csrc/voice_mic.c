/* Stub: no devices, every open fails. N1 replaces this file. */
#include "voice_bridge.h"
#include <string.h>

uint32_t vx_abi_version(void) { return VX_ABI_VERSION; }

int64_t vx_mic_devices(uint8_t *out, size_t cap) {
    size_t len = 2;
    memcpy(out, "[]", len < cap ? len : cap);
    return (int64_t)len;
}

int32_t vx_mic_open(const uint8_t *dev, size_t dev_len, uint64_t *out) {
    (void)dev, (void)dev_len;
    *out = 0;
    return VX_E_UNSUPPORTED;
}

int64_t vx_mic_read(uint64_t mic, float *out, size_t cap) {
    (void)mic, (void)out, (void)cap;
    return VX_E_ARG;
}

uint64_t vx_mic_dropped(uint64_t mic) {
    (void)mic;
    return 0;
}

void vx_mic_close(uint64_t mic) { (void)mic; }

uint64_t vx_test_push(uint64_t mic, const float *in, size_t n) {
    (void)mic, (void)in, (void)n;
    return 0;
}
