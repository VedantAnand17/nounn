#ifndef NOUNN_WHISPER_BRIDGE_H
#define NOUNN_WHISPER_BRIDGE_H
#include <stddef.h>
#include <stdint.h>

#define VW_ABI_VERSION 1u
/* Same meanings as VX_E_* in voice_bridge.h: `nounn` sees one set of codes from every worker. */
enum {
    VW_OK = 0, VW_E_UNSUPPORTED = -2, VW_E_ARG = -4, VW_E_MODEL = -6, VW_E_INFER = -7, VW_E_NOMEM = -8
};

/* Rules: C never calls Blood and never throws. Handles are opaque; 0 is never valid; close(0) is a no-op.
 * Text is UTF-8 pointer plus length, never NUL-terminated. C keeps no pointer after return.
 * Text getters return the full byte length and copy min(len, cap), so a short buffer is visible. */
#ifdef __cplusplus
extern "C" {
#endif
uint32_t vw_abi_version(void);

/* 1 if vw_open would try a GPU for this file, 0 if not, or VW_E_. Loads nothing. */
int32_t vw_gpu(const uint8_t *path, size_t path_len);
/* Uses the discrete GPU, else the integrated one, else the CPU. */
int32_t vw_open(const uint8_t *path, size_t path_len, int32_t threads, uint64_t *out);
int64_t vw_device(uint64_t model, uint8_t *out, size_t cap);
/* 16 kHz mono, at most one 30 s window. */
int32_t vw_decode(uint64_t model, const float *pcm, size_t n, const uint8_t *prompt, size_t prompt_len);
int64_t vw_text(uint64_t model, uint8_t *out, size_t cap);
void    vw_close(uint64_t model);

/* Silero, linked into the program. */
int32_t vw_vad_open(uint64_t *out);
float   vw_vad_feed(uint64_t vad, const float *pcm, size_t n); /* speech probability of 512 samples, or VW_E_ */
void    vw_vad_reset(uint64_t vad);
void    vw_vad_close(uint64_t vad);
#ifdef __cplusplus
}
#endif
#endif
