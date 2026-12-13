// FontEngine.h — public declarations for FontEngine's text drawing API.
// Exposes one extern "C" function that PatternScreen (and other helpers)
// resolve at runtime via dlopen + dlsym. Header is for reference only.
// No templates, no classes — pure C-callable surface. 🔤
#pragma once

#include <stdint.h>

extern "C" int font_draw_text(
    const char* ttf_path,
    int         pixel_height,
    const char* text,
    int         x,
    int         y,
    int         anchor,       // 0 = top-left anchor, 1 = x,y is text center
    uint8_t*    rgba,
    int         buf_w,
    int         buf_h,
    int         r,
    int         g,
    int         b,
    int         a);