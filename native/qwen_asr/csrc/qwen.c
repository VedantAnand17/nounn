#include "../../asr/csrc/voice_bridge.h"
#include "../../asr/csrc/c-api.h"

#include <limits.h>
#include <string.h>
#include <sys/stat.h>

#ifdef _WIN32
#define PATH_MAX 4096
#define stat _stat64
#define S_ISREG(mode) (((mode) & _S_IFMT) == _S_IFREG)
#endif

// sherpa can terminate the process on an incomplete tokenizer or model.
// Check all six required files before constructing any ONNX session.
static int file_path(char *path, const uint8_t *dir, size_t n, const char *suffix) {
    if (!dir || !n || n >= PATH_MAX || strlen(suffix) >= PATH_MAX - n || memchr(dir, 0, n))
        return VX_E_ARG;
    memcpy(path, dir, n);
    memcpy(path + n, suffix, strlen(suffix) + 1);
    struct stat st;
    if (stat(path, &st) || !S_ISREG(st.st_mode) || st.st_size <= 0)
        return VX_E_UNSUPPORTED;
    return VX_OK;
}

// A 20 s segment takes about 280 tokens of audio and prompt. Hindi needs 4.4 tokens per word, so
// 448 cover 100 words. The model's cache is allocated for the total.
enum { MAX_NEW = 448, MAX_TOTAL = 768 };

int32_t vx_qwen_open(const uint8_t *dir, size_t n, int32_t threads, uint64_t *out) {
    if (!out) return VX_E_ARG;
    *out = 0;
    if (threads < 1) return VX_E_ARG;
    char conv[PATH_MAX], enc[PATH_MAX], dec[PATH_MAX], tok[PATH_MAX];
    int rc = file_path(conv, dir, n, "/conv_frontend.onnx");
    if (!rc) rc = file_path(enc, dir, n, "/encoder.int8.onnx");
    if (!rc) rc = file_path(dec, dir, n, "/decoder.int8.onnx");
    if (!rc) rc = file_path(tok, dir, n, "/tokenizer/merges.txt");
    if (!rc) rc = file_path(tok, dir, n, "/tokenizer/tokenizer_config.json");
    if (!rc) rc = file_path(tok, dir, n, "/tokenizer/vocab.json");
    if (rc) return rc;
    *strrchr(tok, '/') = '\0';

    SherpaOnnxOfflineRecognizerConfig config = {0};
    config.feat_config.sample_rate = 16000;
    config.feat_config.feature_dim = 128;
    config.model_config.provider = "cpu";
    config.model_config.num_threads = threads;
    config.model_config.qwen3_asr = (SherpaOnnxOfflineQwen3ASRModelConfig){
        .conv_frontend = conv,
        .encoder = enc,
        .decoder = dec,
        .tokenizer = tok,
        .max_total_len = MAX_TOTAL,
        .max_new_tokens = MAX_NEW,
        .temperature = 1e-6f,
        .top_p = 0.8f,
        .seed = 42,
    };
    config.decoding_method = "greedy_search";
    *out = (uintptr_t)SherpaOnnxCreateOfflineRecognizer(&config);
    return *out ? VX_OK : VX_E_MODEL;
}

int32_t vx_qwen_decode(uint64_t handle, const float *pcm, size_t n, uint8_t *out, size_t cap) {
    const SherpaOnnxOfflineRecognizer *model = (const void *)(uintptr_t)handle;
    if (!model || !pcm || !n || n > INT32_MAX || !out) return VX_E_ARG;
    const SherpaOnnxOfflineStream *stream = SherpaOnnxCreateOfflineStream(model);
    if (!stream) return VX_E_INFER;
    SherpaOnnxAcceptWaveformOffline(stream, 16000, pcm, (int32_t)n);
    SherpaOnnxDecodeOfflineStream(model, stream);
    const SherpaOnnxOfflineRecognizerResult *result = SherpaOnnxGetOfflineStreamResult(stream);
    int32_t rc = VX_E_INFER;
    if (result) {
        if (result->text) {
            size_t len = strlen(result->text);
            if (len <= cap && len <= INT32_MAX) {
                memcpy(out, result->text, len);
                rc = (int32_t)len;
            }
        }
        SherpaOnnxDestroyOfflineRecognizerResult(result);
    }
    SherpaOnnxDestroyOfflineStream(stream);
    return rc;
}

void vx_qwen_close(uint64_t handle) {
    if (handle) SherpaOnnxDestroyOfflineRecognizer((const void *)(uintptr_t)handle);
}
