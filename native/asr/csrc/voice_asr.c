/* Stub: every open and decode fails. N2 replaces this file. */
#include "voice_bridge.h"

uint32_t vx_abi_version(void) { return VX_ABI_VERSION; }

int32_t vx_asr_open(int32_t backend, const uint8_t *dir, size_t dir_len, int32_t threads, uint64_t *out) {
    (void)backend, (void)dir, (void)dir_len, (void)threads;
    *out = 0;
    return VX_E_UNSUPPORTED;
}

int32_t vx_asr_decode(uint64_t asr, const float *pcm, size_t n, int32_t sample_rate,
                      const uint8_t *lang, size_t lang_len, const uint8_t *prompt, size_t prompt_len) {
    (void)asr, (void)pcm, (void)n;
    (void)lang, (void)lang_len, (void)prompt, (void)prompt_len;
    return sample_rate > 0 ? VX_E_UNSUPPORTED : VX_E_ARG;
}

int64_t vx_asr_text(uint64_t asr, uint8_t *out, size_t cap) {
    (void)asr, (void)out, (void)cap;
    return VX_E_ARG;
}

void vx_asr_close(uint64_t asr) { (void)asr; }

int32_t vx_vad_open(const uint8_t *model, size_t model_len, uint64_t *out) {
    (void)model, (void)model_len;
    *out = 0;
    return VX_E_UNSUPPORTED;
}

int32_t vx_vad_feed(uint64_t vad, const float *pcm, size_t n) {
    (void)vad, (void)pcm, (void)n;
    return VX_E_ARG;
}

void vx_vad_reset(uint64_t vad) { (void)vad; }

void vx_vad_close(uint64_t vad) { (void)vad; }
