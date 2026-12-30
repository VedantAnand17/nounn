#include "whisper_bridge.h"
#include "ggml-backend.h"
#include "whisper.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <new>
#include <string>
#include <sys/stat.h>
#include <utility>

#ifdef _WIN32
#include <intrin.h>
#define stat _stat64
#endif

extern "C" const uint8_t vw_silero[], vw_silero_end[];

#if defined(__has_feature)
#if __has_feature(address_sanitizer)
/* ggml allocates its list of Vulkan devices once and leaves it to the end of the process. */
extern "C" const char *__lsan_default_suppressions(void) { return "leak:ggml_backend_vk_reg_get_device\n"; }
#endif
#endif

namespace {

constexpr size_t VAD_WINDOW = 512;
/* Whisper refuses less than 100 ms. */
constexpr size_t SHORTEST = WHISPER_SAMPLE_RATE / 10;
constexpr size_t LONGEST = WHISPER_SAMPLE_RATE * WHISPER_CHUNK_SIZE;
/* What a decode needs on top of the weights. Large turbo takes 831 MiB for a 547 MiB file. */
constexpr size_t WORKSPACE = size_t(384) << 20;
/* Below this a short or accented clip keeps the language of the one before. */
constexpr double SURE = 0.5;

struct Model {
    std::unique_ptr<whisper_context, decltype(&whisper_free)> ctx{nullptr, whisper_free};
    int threads = 0;
    int language = whisper_lang_id("en");
    std::string device = "CPU";
    std::string text;
};

/* Vulkan reports failures as exceptions. None may reach Blood. */
template <typename F> int32_t guarded(F body) {
    try {
        return body();
    } catch (const std::bad_alloc &) {
        return VW_E_NOMEM;
    } catch (const std::exception &e) {
        std::fprintf(stderr, "nounn-whisper: %s\n", e.what());
        return VW_E_INFER;
    } catch (...) {
        return VW_E_INFER;
    }
}

void log_errors(ggml_log_level level, const char *text, void *) {
    if (level == GGML_LOG_LEVEL_ERROR) std::fputs(text, stderr);
}

/* The libraries are built for x86-64-v3. An older CPU would die on an illegal instruction. */
bool cpu_supported() {
#if defined(_WIN32) && defined(_M_X64)
    int regs[4];
    __cpuid(regs, 1);
    constexpr int avx = (1 << 12) | (1 << 27) | (1 << 28) | (1 << 29); // FMA, OSXSAVE, AVX, F16C
    if ((regs[2] & avx) != avx || (_xgetbv(0) & 6) != 6) return false;
    __cpuidex(regs, 7, 0);
    constexpr int avx2 = (1 << 5) | (1 << 8); // AVX2 and BMI2
    return (regs[1] & avx2) == avx2;
#elif defined(__x86_64__)
    return __builtin_cpu_supports("avx2") && __builtin_cpu_supports("fma") &&
           __builtin_cpu_supports("bmi2") && __builtin_cpu_supports("f16c");
#else
    return true;
#endif
}

/* Vulkan lists devices in driver order, often the integrated GPU first. Prefers a discrete one.
 * whisper.cpp aborts when an allocation fails, so a GPU without `need` bytes free is no candidate.
 * Returns the index in whisper's numbering, which counts GPUs only, or -1. */
int best_gpu(size_t need, std::string &name) {
    int best = -1, index = 0;
    std::pair<bool, size_t> best_rank;
    for (size_t i = 0; i < ggml_backend_dev_count(); i++) {
        ggml_backend_dev_t dev = ggml_backend_dev_get(i);
        const auto type = ggml_backend_dev_type(dev);
        if (type != GGML_BACKEND_DEVICE_TYPE_GPU && type != GGML_BACKEND_DEVICE_TYPE_IGPU) continue;
        size_t free = 0, total = 0;
        ggml_backend_dev_memory(dev, &free, &total);
        const std::pair<bool, size_t> rank{type == GGML_BACKEND_DEVICE_TYPE_GPU, total};
        if (free >= need && (best < 0 || rank > best_rank)) {
            best = index;
            best_rank = rank;
            name = ggml_backend_dev_description(dev);
        }
        index++;
    }
    return best;
}

/* Sets the drivers up on its first call. False if there is no such file. */
bool choose(const std::string &file, int &gpu, std::string &name) {
    /* On an RTX 3050 these shaders take 12 s to compile after each driver update and decode no faster. */
#ifdef _WIN32
    for (auto key : {"GGML_VK_DISABLE_COOPMAT2", "GGML_NO_BACKTRACE"})
        if (!std::getenv(key)) _putenv_s(key, "1");
#else
    setenv("GGML_VK_DISABLE_COOPMAT2", "1", 0);
    /* Or an abort starts gdb, which writes into the frames on stdout. */
    setenv("GGML_NO_BACKTRACE", "1", 0);
#endif
    ggml_log_set(log_errors, nullptr);
    whisper_log_set(log_errors, nullptr);
    struct stat info;
    if (stat(file.c_str(), &info) != 0) return false;
    gpu = best_gpu(static_cast<size_t>(info.st_size) + WORKSPACE, name);
    return true;
}

bool load(Model &m, const std::string &path, int gpu) {
    whisper_context_params params = whisper_context_default_params();
    params.use_gpu = gpu >= 0;
    params.gpu_device = std::max(gpu, 0);
    params.flash_attn = true;
    try {
        m.ctx.reset(whisper_init_from_file_with_params(path.c_str(), params));
    } catch (const std::exception &e) {
        std::fprintf(stderr, "nounn-whisper: %s\n", e.what());
    }
    return m.ctx != nullptr;
}

int32_t transcribe(Model &m, const float *pcm, size_t n, const std::string &prompt) {
    whisper_full_params p = whisper_full_default_params(WHISPER_SAMPLING_GREEDY);
    p.n_threads = m.threads;
    p.language = whisper_lang_str(m.language);
    p.initial_prompt = prompt.empty() ? nullptr : prompt.c_str();
    p.no_context = true;
    /* One window, one encode. Timestamps stay on: without them the small models stop at the first pause. */
    p.single_segment = true;
    /* Music and noise otherwise come out as brackets and notes. */
    p.suppress_nst = true;
    p.print_progress = false;
    p.print_realtime = false;
    p.print_timestamps = false;
    if (whisper_full(m.ctx.get(), p, pcm, static_cast<int>(n)) != 0) return VW_E_INFER;
    m.text.clear();
    for (int i = 0; i < whisper_full_n_segments(m.ctx.get()); i++)
        m.text += whisper_full_get_segment_text(m.ctx.get(), i);
    return VW_OK;
}

/* Whisper's own detection encodes the audio a second time. The encoder output of the last decode
 * is still there, so asking it for the language token costs one decoder step. */
int spoken_language(Model &m) {
    whisper_context *ctx = m.ctx.get();
    const whisper_token start = whisper_token_sot(ctx);
    if (whisper_decode(ctx, &start, 1, 0, m.threads) != 0) return m.language;
    const float *logits = whisper_get_logits(ctx);
    int best = 0;
    for (int id = 1; id <= whisper_lang_max_id(); id++)
        if (logits[whisper_token_lang(ctx, id)] > logits[whisper_token_lang(ctx, best)]) best = id;
    double sum = 0;
    for (int id = 0; id <= whisper_lang_max_id(); id++)
        sum += std::exp(double(logits[whisper_token_lang(ctx, id)]) - logits[whisper_token_lang(ctx, best)]);
    return 1 / sum >= SURE ? best : m.language;
}

struct Cursor { const uint8_t *at, *end; };

int64_t copy_out(const std::string &text, uint8_t *out, size_t cap) {
    if (cap && !text.empty()) std::memcpy(out, text.data(), std::min(cap, text.size()));
    return static_cast<int64_t>(text.size());
}

} // namespace

uint32_t vw_abi_version(void) { return VW_ABI_VERSION; }

int32_t vw_gpu(const uint8_t *path, size_t path_len) {
    if (!path || !path_len || std::memchr(path, 0, path_len)) return VW_E_ARG;
    if (!cpu_supported()) return VW_E_UNSUPPORTED;
    return guarded([&] {
        std::string name;
        int gpu = -1;
        if (!choose(std::string(reinterpret_cast<const char *>(path), path_len), gpu, name))
            return static_cast<int32_t>(VW_E_UNSUPPORTED);
        return static_cast<int32_t>(gpu >= 0);
    });
}

int32_t vw_open(const uint8_t *path, size_t path_len, int32_t threads, uint64_t *out) {
    if (!out) return VW_E_ARG;
    *out = 0;
    if (!path || !path_len || std::memchr(path, 0, path_len) || threads <= 0) return VW_E_ARG;
    if (!cpu_supported()) return VW_E_UNSUPPORTED;
    return guarded([&] {
        auto m = std::make_unique<Model>();
        m->threads = threads;
        const std::string file(reinterpret_cast<const char *>(path), path_len);
        std::string name;
        int gpu = -1;
        if (!choose(file, gpu, name)) return static_cast<int32_t>(VW_E_UNSUPPORTED);
        if (gpu >= 0 && load(*m, file, gpu)) m->device = name;
        if (!m->ctx && !load(*m, file, -1)) return static_cast<int32_t>(VW_E_MODEL);
        *out = reinterpret_cast<uintptr_t>(m.release());
        return static_cast<int32_t>(VW_OK);
    });
}

int64_t vw_device(uint64_t model, uint8_t *out, size_t cap) {
    const Model *m = reinterpret_cast<const Model *>(static_cast<uintptr_t>(model));
    return !m || (!out && cap) ? VW_E_ARG : copy_out(m->device, out, cap);
}

int32_t vw_decode(uint64_t model, const float *pcm, size_t n, const uint8_t *prompt, size_t prompt_len) {
    Model *m = reinterpret_cast<Model *>(static_cast<uintptr_t>(model));
    if (!m || (!pcm && n) || n > LONGEST || (!prompt && prompt_len)) return VW_E_ARG;
    m->text.clear();
    if (n < SHORTEST) return VW_OK;
    return guarded([&] {
        const std::string hint(reinterpret_cast<const char *>(prompt), prompt_len);
        const int32_t rc = transcribe(*m, pcm, n, hint);
        if (rc != VW_OK || !whisper_is_multilingual(m->ctx.get())) return rc;
        const int heard = spoken_language(*m);
        if (heard == m->language) return rc;
        /* Decoded as the wrong language, which Whisper answers with a translation. */
        m->language = heard;
        return transcribe(*m, pcm, n, hint);
    });
}

int64_t vw_text(uint64_t model, uint8_t *out, size_t cap) {
    const Model *m = reinterpret_cast<const Model *>(static_cast<uintptr_t>(model));
    return !m || (!out && cap) ? VW_E_ARG : copy_out(m->text, out, cap);
}

void vw_close(uint64_t model) { delete reinterpret_cast<Model *>(static_cast<uintptr_t>(model)); }

int32_t vw_vad_open(uint64_t *out) {
    if (!out) return VW_E_ARG;
    *out = 0;
    if (!cpu_supported()) return VW_E_UNSUPPORTED;
    return guarded([&] {
        whisper_log_set(log_errors, nullptr);
        Cursor cursor{vw_silero, vw_silero_end};
        whisper_model_loader loader{};
        loader.context = &cursor;
        loader.read = [](void *context, void *to, size_t want) {
            Cursor &c = *static_cast<Cursor *>(context);
            const size_t n = std::min(want, static_cast<size_t>(c.end - c.at));
            std::memcpy(to, c.at, n);
            c.at += n;
            return n;
        };
        loader.eof = [](void *context) {
            const Cursor &c = *static_cast<Cursor *>(context);
            return c.at == c.end;
        };
        loader.close = [](void *) {};
        whisper_vad_context_params params = whisper_vad_default_context_params();
        params.n_threads = 1;
        params.use_gpu = false;
        whisper_vad_context *v = whisper_vad_init_with_params(&loader, params);
        if (!v) return static_cast<int32_t>(VW_E_MODEL);
        /* A new context holds whatever the heap held, and would miss the first words. */
        whisper_vad_reset_state(v);
        *out = reinterpret_cast<uintptr_t>(v);
        return static_cast<int32_t>(VW_OK);
    });
}

float vw_vad_feed(uint64_t vad, const float *pcm, size_t n) {
    auto *v = reinterpret_cast<whisper_vad_context *>(static_cast<uintptr_t>(vad));
    if (!v || !pcm || n != VAD_WINDOW) return VW_E_ARG;
    float p = VW_E_INFER;
    const int32_t rc = guarded([&] {
        if (whisper_vad_detect_speech_no_reset(v, pcm, static_cast<int>(n)) && whisper_vad_n_probs(v) == 1)
            p = whisper_vad_probs(v)[0];
        return static_cast<int32_t>(VW_OK);
    });
    return rc == VW_OK ? p : static_cast<float>(rc);
}

void vw_vad_reset(uint64_t vad) {
    if (vad) whisper_vad_reset_state(reinterpret_cast<whisper_vad_context *>(static_cast<uintptr_t>(vad)));
}

void vw_vad_close(uint64_t vad) {
    if (vad) whisper_vad_free(reinterpret_cast<whisper_vad_context *>(static_cast<uintptr_t>(vad)));
}
