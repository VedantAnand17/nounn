#include "voice_bridge.h"
#include "c-api.h"

#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#ifdef _WIN32
#define PATH_MAX 4096
#define stat _stat64
#define strdup _strdup
#define S_ISREG(mode) (((mode) & _S_IFMT) == _S_IFREG)
#endif

typedef struct {
    const SherpaOnnxOfflineRecognizer *recognizer;
    char *text;
} Asr;

uint32_t vx_abi_version(void) { return VX_ABI_VERSION; }

/* Check the entire inventory before entering sherpa. Some missing-model
 * paths in the native runtime terminate the process instead of returning. */
static int model_path(char *path, const uint8_t *base, size_t n, const char *suffix) {
    if (!base || !n || n >= PATH_MAX || memchr(base, 0, n) || strlen(suffix) >= PATH_MAX - n)
        return VX_E_ARG;
    memcpy(path, base, n);
    memcpy(path + n, suffix, strlen(suffix) + 1);
    struct stat info;
    return stat(path, &info) == 0 && S_ISREG(info.st_mode) && info.st_size > 0
               ? VX_OK : VX_E_UNSUPPORTED;
}

int32_t vx_asr_open(int32_t backend, const uint8_t *dir, size_t dir_len, int32_t threads, uint64_t *out) {
    if (!out) return VX_E_ARG;
    *out = 0;
    if (backend != VX_PARAKEET && backend != VX_MOONSHINE) return VX_E_UNSUPPORTED;
    if (threads <= 0) return VX_E_ARG;

    char tokens[PATH_MAX], encoder[PATH_MAX], decoder[PATH_MAX], joiner[PATH_MAX];
    int para = backend == VX_PARAKEET;
    int rc = para ? model_path(tokens, dir, dir_len, "/encoder.int8.weights") : VX_OK;
    if (!rc) rc = model_path(tokens, dir, dir_len, "/tokens.txt");
    if (!rc) rc = model_path(encoder, dir, dir_len, para ? "/encoder.int8.onnx" : "/encoder_model.ort");
    if (!rc) rc = model_path(decoder, dir, dir_len, para ? "/decoder.int8.onnx" : "/decoder_model_merged.ort");
    if (!rc && para) rc = model_path(joiner, dir, dir_len, "/joiner.int8.onnx");
    if (rc) return rc;

    SherpaOnnxOfflineRecognizerConfig config = {0};
    config.feat_config.sample_rate = 16000;
    config.feat_config.feature_dim = 80;
    config.model_config.tokens = tokens;
    config.model_config.provider = "cpu";
    config.model_config.num_threads = threads;
    config.decoding_method = "greedy_search";
    if (para) {
        config.model_config.model_type = "nemo_transducer";
        config.model_config.transducer.encoder = encoder;
        config.model_config.transducer.decoder = decoder;
        config.model_config.transducer.joiner = joiner;
    } else {
        config.model_config.moonshine.encoder = encoder;
        config.model_config.moonshine.merged_decoder = decoder;
    }

    Asr *a = calloc(1, sizeof(*a));
    if (!a) return VX_E_NOMEM;
    a->recognizer = SherpaOnnxCreateOfflineRecognizer(&config);
    if (!a->recognizer) {
        free(a);
        return VX_E_MODEL;
    }
    *out = (uintptr_t)a;
    return VX_OK;
}

int32_t vx_asr_decode(uint64_t asr, const float *pcm, size_t n, int32_t sample_rate,
                      const uint8_t *lang, size_t lang_len, const uint8_t *prompt, size_t prompt_len) {
    /* These two backends have no per-stream language or prompt controls. */
    (void)lang, (void)lang_len, (void)prompt, (void)prompt_len;
    if (sample_rate <= 0 || n > INT32_MAX || (!pcm && n)) return VX_E_ARG;
    Asr *a = (Asr *)(uintptr_t)asr;
    if (!a) return VX_E_UNSUPPORTED;
    free(a->text);
    a->text = NULL;
    if (!n) return VX_OK;

    const SherpaOnnxOfflineStream *stream = SherpaOnnxCreateOfflineStream(a->recognizer);
    if (!stream) return VX_E_INFER;
    /* Let sherpa resample downmixed WAVs at their source rate. */
    SherpaOnnxAcceptWaveformOffline(stream, sample_rate, pcm, (int32_t)n);
    SherpaOnnxDecodeOfflineStream(a->recognizer, stream);
    const SherpaOnnxOfflineRecognizerResult *result = SherpaOnnxGetOfflineStreamResult(stream);
    int rc = VX_E_INFER;
    if (result) {
        if (result->text) {
            a->text = strdup(result->text);
            rc = a->text ? VX_OK : VX_E_NOMEM;
        }
        SherpaOnnxDestroyOfflineRecognizerResult(result);
    }
    SherpaOnnxDestroyOfflineStream(stream);
    return rc;
}

int64_t vx_asr_text(uint64_t asr, uint8_t *out, size_t cap) {
    Asr *a = (Asr *)(uintptr_t)asr;
    if (!a || (!out && cap)) return VX_E_ARG;
    size_t n = a->text ? strlen(a->text) : 0;
    if (cap && n) memcpy(out, a->text, n < cap ? n : cap);
    return (int64_t)n;
}

void vx_asr_close(uint64_t asr) {
    Asr *a = (Asr *)(uintptr_t)asr;
    if (!a) return;
    SherpaOnnxDestroyOfflineRecognizer(a->recognizer);
    free(a->text);
    free(a);
}

int32_t vx_vad_open(const uint8_t *model, size_t model_len, uint64_t *out) {
    if (!out) return VX_E_ARG;
    *out = 0;
    char path[PATH_MAX];
    int rc = model_path(path, model, model_len, "");
    if (rc) return rc;
    SherpaOnnxVadModelConfig config = {0};
    config.sample_rate = 16000;
    config.num_threads = 1;
    config.provider = "cpu";
    config.silero_vad.model = path;
    config.silero_vad.window_size = 512;
    config.silero_vad.threshold = 0.5f;
    config.silero_vad.min_speech_duration = 0.15f;
    config.silero_vad.min_silence_duration = 0.4f;
    config.silero_vad.max_speech_duration = 20.0f;
    *out = (uintptr_t)SherpaOnnxCreateVoiceActivityDetector(&config, 30.0f);
    return *out ? VX_OK : VX_E_MODEL;
}

int32_t vx_vad_feed(uint64_t vad, const float *pcm, size_t n) {
    const SherpaOnnxVoiceActivityDetector *v = (const void *)(uintptr_t)vad;
    if (!v || (!pcm && n) || n > INT32_MAX) return VX_E_ARG;
    if (n) SherpaOnnxVoiceActivityDetectorAcceptWaveform(v, pcm, (int32_t)n);
    /* Blood owns the padded segments. Drop sherpa's duplicate copies. */
    while (!SherpaOnnxVoiceActivityDetectorEmpty(v)) SherpaOnnxVoiceActivityDetectorPop(v);
    return SherpaOnnxVoiceActivityDetectorDetected(v);
}

void vx_vad_reset(uint64_t vad) {
    if (vad) SherpaOnnxVoiceActivityDetectorReset((const void *)(uintptr_t)vad);
}

void vx_vad_close(uint64_t vad) {
    if (vad) SherpaOnnxDestroyVoiceActivityDetector((const void *)(uintptr_t)vad);
}
