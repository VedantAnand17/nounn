/* The four tray icons, drawn at any size. Each state has its own shape as well as its own color:
 * a grey key with a caret, the red key held down, a white key with three dots, a yellow key with "!".
 * The proportions are those of branding/app-icon.svg on its 64 unit grid. */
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

static bool in_key(float x, float y, float left, float top, float right, float bottom, float r) {
    if (!in_box(x, y, left, top, right, bottom)) return false;
    float cx = x < left + r ? left + r : x > right - r ? right - r : x;
    float cy = y < top + r ? top + r : y > bottom - r ? bottom - r : y;
    return in_disc(x, y, cx, cy, r);
}

/* 0xRRGGBB, or -1 where the icon is transparent. */
static int32_t icon_color(int32_t face, float x, float y) {
    x *= 64;
    y *= 64;
    bool raised = in_key(x, y, 4, 4, 60, 48, 14);
    bool side = in_key(x, y, 4, 14, 60, 60, 14);
    switch (face) {
    case 0: /* one color with a gap below the top, so it reads on a dark and on a light panel */
        if (raised) return in_box(x, y, 16, 12, 24, 40) ? -1 : 0x909090;
        return side && !in_key(x, y, 4, 8, 60, 52, 14) ? 0x909090 : -1;
    case 1:
        if (!in_key(x, y, 4, 16, 60, 60, 14)) return -1;
        return in_box(x, y, 16, 24, 24, 52) ? 0xffffff : 0xd83a12;
    case 2:
        if (raised) {
            for (int i = -1; i <= 1; i++) {
                if (in_disc(x, y, 32 + 16 * (float)i, 26, 5)) return 0x1c1a19;
            }
            return in_key(x, y, 8, 8, 56, 44, 10) ? 0xf7f7f5 : 0x76746f;
        }
        return side ? 0x76746f : -1;
    default:
        if (raised) return in_box(x, y, 28, 12, 36, 28) || in_box(x, y, 28, 32, 36, 40) ? 0x1c1a19 : 0xf2b417;
        return side ? 0x8a6200 : -1;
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
