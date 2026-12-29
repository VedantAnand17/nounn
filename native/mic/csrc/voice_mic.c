#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L
#endif
#include "voice_bridge.h"

#include <stdatomic.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#define MA_NO_DECODING
#define MA_NO_ENCODING
#define MA_NO_RESOURCE_MANAGER
#define MA_NO_NODE_GRAPH
#define MA_NO_ENGINE
#define MA_NO_GENERATION
#define MINIAUDIO_IMPLEMENTATION
#include "miniaudio.h"

enum { CAPACITY = 131072, MASK = CAPACITY - 1 };

typedef struct {
    _Atomic uint64_t read, write, dropped;
    float samples[CAPACITY];
} Ring;

typedef struct {
    Ring ring;
    ma_context context;
    ma_device device;
    atomic_bool lost;
    bool stopped_test;
} Mic;

uint32_t vx_abi_version(void) { return VX_ABI_VERSION; }

/* Each side owns one cursor. Acquire observes the peer's completed copies
 * before we reuse its slots. Unsigned subtraction works across rollover. */
static size_t push(Ring *ring, const float *in, size_t n) {
    uint64_t write = atomic_load_explicit(&ring->write, memory_order_relaxed);
    uint64_t read = atomic_load_explicit(&ring->read, memory_order_acquire);
    size_t space = CAPACITY - (write - read);
    size_t count = n < space ? n : space;
    size_t at = write & MASK;
    size_t first = count < CAPACITY - at ? count : CAPACITY - at;
    memcpy(ring->samples + at, in, first * sizeof(float));
    if (count > first) {
        memcpy(ring->samples, in + first, (count - first) * sizeof(float));
    }
    atomic_store_explicit(&ring->write, write + count, memory_order_release);
    if (n > count) {
        atomic_fetch_add_explicit(&ring->dropped, n - count, memory_order_relaxed);
    }
    return count;
}

static void capture(ma_device *device, void *out, const void *in, ma_uint32 frames) {
    (void)out;
    Mic *mic = device->pUserData;
    if (in) push(&mic->ring, in, frames);
}

/* A reroute is no loss: miniaudio reports it after the stream already runs on the new device. */
static void notify(const ma_device_notification *event) {
    Mic *mic = event->pDevice->pUserData;
    if (event->type == ma_device_notification_type_stopped ||
        event->type == ma_device_notification_type_interruption_began) {
        atomic_store_explicit(&mic->lost, true, memory_order_release);
    }
}

uint64_t vx_test_push(uint64_t handle, const float *in, size_t n) {
    Mic *mic = (Mic *)(uintptr_t)handle;
    if (!mic || !mic->stopped_test || !in) return 0;
    return push(&mic->ring, in, n);
}

/* Test hook: what the backend does when a stream stops, moves or is interrupted. */
int32_t vx_test_notify(uint64_t handle, int32_t type) {
    Mic *mic = (Mic *)(uintptr_t)handle;
    if (!mic || !mic->stopped_test) return VX_E_ARG;
    ma_device_notification event = { .pDevice = &mic->device, .type = (ma_device_notification_type)type };
    notify(&event);
    return VX_OK;
}

int64_t vx_mic_read(uint64_t handle, float *out, size_t cap) {
    Mic *mic = (Mic *)(uintptr_t)handle;
    if (!mic || (!out && cap)) return VX_E_ARG;
    /* A backend that fails to stop after unplugging may omit the notification. */
    if (atomic_load_explicit(&mic->lost, memory_order_acquire) ||
        (!mic->stopped_test && !ma_device_is_started(&mic->device))) {
        return VX_E_LOST;
    }
    if (!cap) return 0;

    Ring *ring = &mic->ring;
    uint64_t read = atomic_load_explicit(&ring->read, memory_order_relaxed);
    uint64_t write = atomic_load_explicit(&ring->write, memory_order_acquire);
    size_t available = write - read;
    size_t count = cap < available ? cap : available;
    size_t at = read & MASK;
    size_t first = count < CAPACITY - at ? count : CAPACITY - at;
    memcpy(out, ring->samples + at, first * sizeof(float));
    if (count > first) {
        memcpy(out + first, ring->samples, (count - first) * sizeof(float));
    }
    atomic_store_explicit(&ring->read, read + count, memory_order_release);
    return (int64_t)count;
}

uint64_t vx_mic_dropped(uint64_t handle) {
    Mic *mic = (Mic *)(uintptr_t)handle;
    return mic ? atomic_load_explicit(&mic->ring.dropped, memory_order_relaxed) : 0;
}

static int32_t mic_error(ma_result result) {
    switch (result) {
        case MA_SUCCESS: return VX_OK;
        case MA_ACCESS_DENIED: return VX_E_DENIED;
        case MA_OUT_OF_MEMORY: return VX_E_NOMEM;
        case MA_INVALID_ARGS: return VX_E_ARG;
        case MA_FORMAT_NOT_SUPPORTED:
        case MA_DEVICE_TYPE_NOT_SUPPORTED:
        case MA_NO_BACKEND:
        case MA_BACKEND_NOT_ENABLED: return VX_E_UNSUPPORTED;
        default: return VX_E_LOST;
    }
}

/* Blood's isolated test host has no physical microphones. Never probe or
 * start the user's hardware there. The null backend is opt-in for capture. */
static ma_result init_context(ma_context *context, bool synthetic) {
    const ma_backend backend = ma_backend_null;
    if (synthetic || getenv("BLOOD_WS_TEST_DB")) {
        return ma_context_init(&backend, 1, NULL, context);
    }
    return ma_context_init(NULL, 0, NULL, context);
}

static const char hex[] = "0123456789abcdef";
enum { ID_MAX = 3 + 2 * sizeof(ma_device_id) };

/* Miniaudio compares the ID union byte-for-byte. Include its backend and
 * omit trailing zeroes. Re-enumerate on open so stale IDs cannot select
 * another device by index or inject arbitrary backend-specific options. */
static size_t encode_id(ma_backend backend, const ma_device_id *id, char *out) {
    const unsigned char *bytes = (const unsigned char *)id;
    size_t len = sizeof(*id);
    while (len && !bytes[len - 1]) --len;
    out[0] = hex[backend >> 4];
    out[1] = hex[backend & 15];
    out[2] = ':';
    for (size_t i = 0; i < len; ++i) {
        out[3 + 2 * i] = hex[bytes[i] >> 4];
        out[4 + 2 * i] = hex[bytes[i] & 15];
    }
    return 3 + 2 * len;
}

typedef struct {
    uint8_t *out;
    size_t cap, len;
} Json;

static void append(Json *json, const char *s, size_t n) {
    if (json->len < json->cap) {
        size_t left = json->cap - json->len;
        memcpy(json->out + json->len, s, n < left ? n : left);
    }
    json->len += n;
}

static void append_text(Json *json, const char *text) {
    append(json, text, strlen(text));
}

/* Length of the well-formed UTF-8 character at `s`, or 0. Reads no byte after a mismatch. */
static size_t utf8_length(const unsigned char *s, size_t n) {
    if (s[0] < 0x80) return 1;
    size_t len = s[0] >= 0xf0 ? 4 : s[0] >= 0xe0 ? 3 : 2;
    if (s[0] < 0xc2 || s[0] > 0xf4 || len > n) return 0;
    /* Overlong forms, surrogates and values past U+10FFFF differ in the second byte. */
    unsigned char low = s[0] == 0xe0 ? 0xa0 : s[0] == 0xf0 ? 0x90 : 0x80;
    unsigned char high = s[0] == 0xed ? 0x9f : s[0] == 0xf4 ? 0x8f : 0xbf;
    if (s[1] < low || s[1] > high) return 0;
    for (size_t i = 2; i < len; ++i) {
        if ((s[i] & 0xc0) != 0x80) return 0;
    }
    return len;
}

/* Drivers choose these names and miniaudio may cut one inside a character. One bad name must
 * not cost the whole list, so control characters become spaces and broken bytes U+FFFD. */
static void append_name(Json *json, const char *name, size_t n) {
    while (n) {
        size_t len = utf8_length((const unsigned char *)name, n);
        unsigned char c = (unsigned char)*name;
        if (!len) {
            append_text(json, "\xef\xbf\xbd");
            len = 1;
        } else if (c < 0x20 || c == 0x7f) {
            append(json, " ", 1);
        } else {
            if (c == '"' || c == '\\') append(json, "\\", 1);
            append(json, name, len);
        }
        name += len;
        n -= len;
    }
}

/* Test hook: how a device name appears in the list. */
int64_t vx_test_name(const uint8_t *name, size_t n, uint8_t *out, size_t cap) {
    if ((!name && n) || (!out && cap)) return VX_E_ARG;
    Json json = { out, cap, 0 };
    append_name(&json, (const char *)name, n);
    return (int64_t)json.len;
}

int64_t vx_mic_devices(uint8_t *out, size_t cap) {
    if (!out && cap) return VX_E_ARG;
    ma_context context;
    ma_result result = init_context(&context, false);
    if (result != MA_SUCCESS) return mic_error(result);

    ma_device_info *devices = NULL;
    ma_uint32 count = 0;
    if (context.backend != ma_backend_null) {
        result = ma_context_get_devices(&context, NULL, NULL, &devices, &count);
    }
    Json json = { out, cap, 0 };
    append_text(&json, "[");
    if (result == MA_SUCCESS) {
        for (ma_uint32 i = 0; i < count; ++i) {
            char id[ID_MAX];
            size_t n = encode_id(context.backend, &devices[i].id, id);
            if (i) append_text(&json, ",");
            append_text(&json, "{\"id\":\"");
            append(&json, id, n);
            append_text(&json, "\",\"name\":\"");
            append_name(&json, devices[i].name, strlen(devices[i].name));
            append_text(&json, "\",\"default\":");
            append_text(&json, devices[i].isDefault ? "true}" : "false}");
        }
    }
    append_text(&json, "]");
    ma_context_uninit(&context);
    return result == MA_SUCCESS ? (int64_t)json.len : mic_error(result);
}

static int32_t find_device(ma_context *context, const uint8_t *dev, size_t len,
                           ma_device_id *selected) {
    ma_device_info *devices;
    ma_uint32 count;
    ma_result result = ma_context_get_devices(context, NULL, NULL, &devices, &count);
    if (result != MA_SUCCESS) return mic_error(result);
    for (ma_uint32 i = 0; i < count; ++i) {
        char id[ID_MAX];
        if (encode_id(context->backend, &devices[i].id, id) == len &&
            !memcmp(dev, id, len)) {
            *selected = devices[i].id;
            return VX_OK;
        }
    }
    return VX_E_LOST;
}

int32_t vx_mic_open(const uint8_t *dev, size_t len, uint64_t *out) {
    if (!out) return VX_E_ARG;
    *out = 0;
    if (!dev && len) return VX_E_ARG;
    bool stopped_test = len == 4 && !memcmp(dev, "test", 4);
    bool synthetic = stopped_test || (len == 4 && !memcmp(dev, "null", 4));
    if (len && !synthetic && (len < 3 || len > ID_MAX || dev[2] != ':')) {
        return VX_E_UNSUPPORTED;
    }

    Mic *mic = calloc(1, sizeof(*mic));
    if (!mic) return VX_E_NOMEM;
    atomic_init(&mic->ring.read, 0);
    atomic_init(&mic->ring.write, 0);
    atomic_init(&mic->ring.dropped, 0);
    atomic_init(&mic->lost, false);
    if (!atomic_is_lock_free(&mic->ring.read) || !atomic_is_lock_free(&mic->ring.write) ||
        !atomic_is_lock_free(&mic->ring.dropped) || !atomic_is_lock_free(&mic->lost)) {
        free(mic);
        return VX_E_UNSUPPORTED;
    }

    mic->stopped_test = stopped_test;
    int32_t rc = mic_error(init_context(&mic->context, synthetic));
    if (rc != VX_OK) goto free_mic;
    if (!synthetic && mic->context.backend == ma_backend_null) {
        rc = VX_E_LOST;
        goto free_context;
    }

    ma_device_config config = ma_device_config_init(ma_device_type_capture);
    ma_device_id selected;
    if (len && !synthetic) {
        rc = find_device(&mic->context, dev, len, &selected);
        if (rc != VX_OK) goto free_context;
        config.capture.pDeviceID = &selected;
    }
    config.capture.format = ma_format_f32;
    config.capture.channels = 1;
    config.sampleRate = 16000;
    config.dataCallback = capture;
    config.notificationCallback = notify;
    config.pUserData = mic;
    rc = mic_error(ma_device_init(&mic->context, &config, &mic->device));
    if (rc != VX_OK) goto free_context;
    if (!stopped_test) {
        rc = mic_error(ma_device_start(&mic->device));
        if (rc != VX_OK) {
            ma_device_uninit(&mic->device);
            goto free_context;
        }
    }
    *out = (uint64_t)(uintptr_t)mic;
    return VX_OK;

free_context:
    ma_context_uninit(&mic->context);
free_mic:
    free(mic);
    return rc;
}

void vx_mic_close(uint64_t handle) {
    Mic *mic = (Mic *)(uintptr_t)handle;
    if (!mic) return;
    /* Uninit stops the backend and joins the device thread before returning. */
    ma_device_uninit(&mic->device);
    ma_context_uninit(&mic->context);
    free(mic);
}
