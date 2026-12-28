/* The four tray icons, drawn at any size. Each state has its own outline as well as its own
 * color: a grey microphone, a microphone on a red disc, dots on a blue disc, a yellow triangle. */
#ifndef VX_TRAY_ICON_H
#define VX_TRAY_ICON_H

#include <stdbool.h>
#include <stdint.h>

/* Coordinates run from 0 to 1, with y pointing down. */
static bool in_disc(float x, float y, float cx, float cy, float r) {
    return (x - cx) * (x - cx) + (y - cy) * (y - cy) <= r * r;
}

static bool in_box(float x, float y, float left, float top, float right, float bottom) {
    return x >= left && x <= right && y >= top && y <= bottom;
}

static bool in_microphone(float x, float y) {
    bool body = in_box(x, y, 0.36f, 0.19f, 0.64f, 0.44f) || in_disc(x, y, 0.5f, 0.19f, 0.14f) ||
                in_disc(x, y, 0.5f, 0.44f, 0.14f);
    bool cradle = y >= 0.44f && in_disc(x, y, 0.5f, 0.44f, 0.29f) && !in_disc(x, y, 0.5f, 0.44f, 0.21f);
    bool stand = in_box(x, y, 0.46f, 0.70f, 0.54f, 0.90f) || in_box(x, y, 0.32f, 0.87f, 0.68f, 0.95f);
    return body || cradle || stand;
}

/* 0xRRGGBB, or -1 where the icon is transparent. */
static int32_t icon_color(int32_t face, float x, float y) {
    switch (face) {
    case 0: return in_microphone(x, y) ? 0x909090 : -1;
    case 1:
        if (!in_disc(x, y, 0.5f, 0.5f, 0.5f)) return -1;
        return in_microphone((x - 0.5f) / 0.7f + 0.5f, (y - 0.5f) / 0.7f + 0.5f) ? 0xffffff : 0xe01b24;
    case 2:
        if (!in_disc(x, y, 0.5f, 0.5f, 0.5f)) return -1;
        for (int i = -1; i <= 1; i++) {
            if (in_disc(x, y, 0.5f + 0.25f * (float)i, 0.5f, 0.09f)) return 0xffffff;
        }
        return 0x1c71d8;
    default: {
        float half = (y - 0.04f) * 0.55f; /* the triangle widens downwards */
        if (y > 0.94f || x < 0.5f - half || x > 0.5f + half) return -1;
        return in_box(x, y, 0.45f, 0.34f, 0.55f, 0.65f) || in_disc(x, y, 0.5f, 0.78f, 0.065f) ? 0x241f31 : 0xf5c211;
    }
    }
}

/* ARGB in network byte order without premultiplied alpha, as the tray protocol wants it. */
static void draw_icon(int32_t face, int size, uint8_t *out) {
    enum { GRID = 4 }; /* samples per pixel and axis */
    for (int i = 0; i < size * size; i++) {
        uint32_t hits = 0, sum[3] = {0};
        for (int s = 0; s < GRID * GRID; s++) {
            float x = ((float)(i % size) + ((float)(s % GRID) + 0.5f) / GRID) / (float)size;
            float y = ((float)(i / size) + ((float)(s / GRID) + 0.5f) / GRID) / (float)size;
            int32_t color = icon_color(face, x, y);
            if (color < 0) continue;
            hits++;
            for (int c = 0; c < 3; c++) sum[c] += (uint32_t)color >> (16 - 8 * c) & 0xff;
        }
        *out++ = (uint8_t)(hits * 255 / (GRID * GRID));
        for (int c = 0; c < 3; c++) *out++ = hits ? (uint8_t)(sum[c] / hits) : 0;
    }
}

#endif
