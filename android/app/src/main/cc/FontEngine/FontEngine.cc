// FontEngine.cc — TTF → RGBA text rasterizer helper lib.
// Uses vendored stb_truetype to load any TTF from disk, rasterize each
// glyph at the requested pixel height, and alpha-blend it onto a caller-owned
// RGBA buffer. Exports font_draw_text for dlopen consumers. No state kept.
// Handles letters, digits, and punctuation from the TTF cmap. 🔤
#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"

#include "FontEngine.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

// function:read_file — reads whole file into malloc'd buffer, returns buf + size. calls: fopen, fseek, ftell, fread, fclose.
static unsigned char* read_file(const char* path, long* out_size) {
    FILE* f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz <= 0) { fclose(f); return NULL; }
    unsigned char* buf = (unsigned char*)malloc((size_t)sz);
    if (!buf) { fclose(f); return NULL; }
    if (fread(buf, 1, (size_t)sz, f) != (size_t)sz) {
        free(buf); fclose(f); return NULL;
    }
    fclose(f);
    *out_size = sz;
    return buf;
}

// function:blend_pixel — alpha-blends color (cr,cg,cb,ca) at coverage 0..1 onto RGBA pixel px. calls: none.
static inline void blend_pixel(uint8_t* px, uint8_t cr, uint8_t cg, uint8_t cb,
                               uint8_t ca, float cov) {
    if (cov <= 0.0f) return;
    if (cov > 1.0f) cov = 1.0f;
    float srcA = (ca / 255.0f) * cov;
    float dstA = px[3] / 255.0f;
    float outA = srcA + dstA * (1.0f - srcA);
    if (outA <= 0.0f) { px[0] = px[1] = px[2] = px[3] = 0; return; }
    float inv = 1.0f - srcA;
    px[0] = (uint8_t)((cr * srcA + px[0] * dstA * inv) / outA);
    px[1] = (uint8_t)((cg * srcA + px[1] * dstA * inv) / outA);
    px[2] = (uint8_t)((cb * srcA + px[2] * dstA * inv) / outA);
    px[3] = (uint8_t)(outA * 255.0f + 0.5f);
}

// function:font_draw_text — loads TTF, walks the string, rasterizes every codepoint, blends onto rgba. anchor=0 top-left, anchor=1 centered at x,y. calls: read_file, stbtt_*.
extern "C" int font_draw_text(
    const char* ttf_path,
    int         pixel_height,
    const char* text,
    int         x,
    int         y,
    int         anchor,
    uint8_t*    rgba,
    int         buf_w,
    int         buf_h,
    int         cr,
    int         cg,
    int         cb,
    int         ca)
{
    if (!ttf_path || !text || !rgba || buf_w <= 0 || buf_h <= 0 || pixel_height <= 0)
        return -1;

    long fsz = 0;
    unsigned char* ttf = read_file(ttf_path, &fsz);
    if (!ttf) return -2;

    stbtt_fontinfo font;
    if (!stbtt_InitFont(&font, ttf, stbtt_GetFontOffsetForIndex(ttf, 0))) {
        free(ttf);
        return -3;
    }

    float scale = stbtt_ScaleForPixelHeight(&font, (float)pixel_height);
    int ascent = 0, descent = 0, lineGap = 0;
    stbtt_GetFontVMetrics(&font, &ascent, &descent, &lineGap);
    int baseline = (int)(ascent * scale);

    // measure total advance width for centering
    float penXf = 0.0f;
    for (const char* p = text; *p; p++) {
        int cp = (unsigned char)*p;
        int adv = 0, lsb = 0;
        stbtt_GetCodepointHMetrics(&font, cp, &adv, &lsb);
        penXf += adv * scale;
    }
    int totalW = (int)penXf;

    int originX = x;
    int originY = y;
    if (anchor == 1) {
        originX = x - totalW / 2;
        originY = y - pixel_height / 2;
    }

    penXf = 0.0f;
    for (const char* p = text; *p; p++) {
        int cp = (unsigned char)*p;
        int adv = 0, lsb = 0;
        stbtt_GetCodepointHMetrics(&font, cp, &adv, &lsb);

        int gw = 0, gh = 0, gx = 0, gy = 0;
        unsigned char* bmp = stbtt_GetCodepointBitmap(&font, 0, scale, cp,
                                                      &gw, &gh, &gx, &gy);
        if (bmp) {
            int bx = originX + (int)penXf + gx;
            int by = originY + baseline + gy;
            for (int yy = 0; yy < gh; yy++) {
                int dy = by + yy;
                if (dy < 0 || dy >= buf_h) continue;
                for (int xx = 0; xx < gw; xx++) {
                    int dx = bx + xx;
                    if (dx < 0 || dx >= buf_w) continue;
                    float cov = bmp[yy * gw + xx] / 255.0f;
                    uint8_t* px = rgba + ((size_t)dy * buf_w + dx) * 4;
                    blend_pixel(px, (uint8_t)cr, (uint8_t)cg, (uint8_t)cb, (uint8_t)ca, cov);
                }
            }
            stbtt_FreeBitmap(bmp, NULL);
        }
        penXf += adv * scale;
    }

    free(ttf);
    return 0;
}