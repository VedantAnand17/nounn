#ifndef VOICE_BRIDGE_H
#define VOICE_BRIDGE_H
#include <stddef.h>
#include <stdint.h>

#define VX_ABI_VERSION 1u
enum {
    VX_OK = 0, VX_E_DENIED = -1, VX_E_UNSUPPORTED = -2, VX_E_LOST = -3, VX_E_ARG = -4,
    VX_E_STATE = -5, VX_E_MODEL = -6, VX_E_INFER = -7, VX_E_NOMEM = -8
};
enum { VX_PARAKEET = 1, VX_MOONSHINE = 2, VX_WHISPER = 3 };

/* Rules: C never calls Blood. Handles are opaque; 0 is never valid; close(0) is a no-op.
 * Text is UTF-8 pointer plus length, never NUL-terminated. C keeps no pointer after return.
 * Text getters return the full byte length and copy min(len, cap), so a short buffer is visible. */
uint32_t vx_abi_version(void);

/* mic half: voice_mic.c, linked into `nounn` only */
int64_t  vx_mic_devices(uint8_t *out, size_t cap);            /* JSON [{id,name,default}] */
int32_t  vx_mic_open(const uint8_t *dev, size_t dev_len, uint64_t *out); /* "" = default */
int64_t  vx_mic_read(uint64_t mic, float *out, size_t cap);   /* never blocks; samples or VX_E_ */
uint64_t vx_mic_dropped(uint64_t mic);                        /* overflow is counted */
void     vx_mic_close(uint64_t mic);
uint64_t vx_test_push(uint64_t mic, const float *in, size_t n); /* what the audio callback does */

/* asr half: voice_asr.c, linked into `nounn-asr` only; calls may block */
int32_t  vx_asr_open(int32_t backend, const uint8_t *dir, size_t dir_len, int32_t threads, uint64_t *out);
int32_t  vx_asr_decode(uint64_t asr, const float *pcm, size_t n, int32_t sample_rate,
                       const uint8_t *lang, size_t lang_len, const uint8_t *prompt, size_t prompt_len);
int64_t  vx_asr_text(uint64_t asr, uint8_t *out, size_t cap);
void     vx_asr_close(uint64_t asr);
int32_t  vx_vad_open(const uint8_t *model, size_t model_len, uint64_t *out);
int32_t  vx_vad_feed(uint64_t vad, const float *pcm, size_t n); /* 1 speech, 0 silence, or VX_E_ */
void     vx_vad_reset(uint64_t vad);
void     vx_vad_close(uint64_t vad);
#endif
