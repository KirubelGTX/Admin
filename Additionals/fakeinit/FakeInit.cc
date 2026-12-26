// FakeInit.cc — fake /init (PID 1) for Android boot.img ramdisk, static aarch64.
// Mounts /dev, makes fb0 + event nodes, shows slider + keyboard UI (FontEngine).
// ENTER with text: sets SecureBox marker, loads /admin.modules, shows BOOTING.
// Then umounts /dev, forks "success" log holder, execv /system/bin/init.

#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <cerrno>
#include <fcntl.h>
#include <unistd.h>
#include <sys/prctl.h>
#include <sys/syscall.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <linux/fb.h>
#include <linux/input.h>
#include <stdint.h>
#include <time.h>
#include <math.h>
#include "include/FontEngine.cc"

#define SECUREBOX_MARKER_START "__SECUREBOX_START__"
#define SECUREBOX_MARKER_END   "__SECUREBOX_END__"

#define DEV_ROOT             "/dev"
#define FB0_PATH             "/dev/graphics/fb0"
#define TOUCH_PATH           "/dev/input/event4"
#define TRACK_X0             40
#define TRACK_Y0             2040
#define TRACK_X1             1040
#define TRACK_Y1             2240
#define TRACK_BORDER         4
#define TRACK_RADIUS         30
#define THUMB_W              140
#define THUMB_X_MIN          74
#define THUMB_X_MAX          866
#define THUMB_Y0             2070
#define THUMB_Y1             2210
#define THUMB_RADIUS         30
#define FADE_MS              400
#define BIG_X0               40
#define BIG_Y0               1658
#define BIG_X1               1040
#define BIG_Y1               2400
#define BIG_RADIUS           30
#define BIG_BORDER           4
#define GLYPH_BOX            96
#define GLYPH_SIZE           60
#define LABEL_BOX_W          240
#define LABEL_BOX_H          96
#define LABEL_SIZE           40
#define BOOTING_FRAMES       90
#define HINT_BOX_W           600
#define TEXT_BOX_W           1080
#define TEXT_BOX_H           160

// function:set_name — set this process's comm via PR_SET_NAME. calls: prctl.
static void set_name(const char* name) {
    prctl(PR_SET_NAME, name, 0, 0, 0);
}

// function:log_kmsg — best-effort write to /dev/kmsg. calls: open, write, close.
static void log_kmsg(const char* msg) {
    int fd = open("/dev/kmsg", O_WRONLY);
    if (fd < 0) return;
    write(fd, msg, strlen(msg));
    close(fd);
}

// function:try_load_module — open path, finit_module it, return 0 on success or errno on failure. calls: open, syscall, close.
static int try_load_module(const char* path) {
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return errno;
    errno = 0;
    long rc = syscall(SYS_finit_module, fd, "", 0);
    int e = errno;
    close(fd);
    if (rc == 0) return 0;
    return e ? e : -1;
}

// g_mod_total / g_mod_failed — counters set by load_admin_modules, used in main log. 🔧
static int g_mod_total = 0;
static int g_mod_failed = 0;

// function:load_admin_modules — reads /admin.modules line by line (in order), finit_module each, sleeps 100ms between loads, count+log results. returns 0. calls: fopen, fgets, strlen, snprintf, try_load_module, log_kmsg, fclose, nanosleep.
static int load_admin_modules(void) {
    g_mod_total = 0;
    g_mod_failed = 0;
    FILE* f = fopen("/admin.modules", "r");
    if (!f) {
        log_kmsg("fakeinit: /admin.modules open failed, no modules loaded\n");
        return 0;
    }
    char line[256];
    struct timespec gap_ts = {0, 100 * 1000000L};
    int first = 1;
    while (fgets(line, sizeof(line), f) != nullptr) {
        size_t len = strlen(line);
        while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r')) line[--len] = '\0';
        if (len == 0) continue;
        if (!first) nanosleep(&gap_ts, nullptr);
        first = 0;
        char path[256];
        snprintf(path, sizeof(path), "%s", line);
        int rc = try_load_module(path);
        g_mod_total++;
        if (rc != 0) g_mod_failed++;
        char mk[320];
        snprintf(mk, sizeof(mk), "fakeinit: load %s rc=%d\n", line, rc);
        log_kmsg(mk);
    }
    fclose(f);
    char mk[160];
    snprintf(mk, sizeof(mk), "fakeinit: admin.modules total=%d failed=%d\n", g_mod_total, g_mod_failed);
    log_kmsg(mk);
    return 0;
}

// typedef:font_draw_fn — FontEngine font_draw_text signature. calls: nothing.
typedef int (*font_draw_fn)(const char*, int, const char*, int, int, int, uint8_t*, int, int, int, int, int, int);
// g_font_draw — FontEngine fn ptr, set inside init_cache. calls: nothing.
static font_draw_fn g_font_draw = nullptr;
// g_ttf_path — TTF file at boot.img ramdisk root. calls: nothing.
static const char* g_ttf_path = "/font.ttf";
// g_glyphs — per-ASCII-char cached RGBA glyph bitmaps (GLYPH_BOX x GLYPH_BOX), nullptr = not cached. calls: nothing.
static uint8_t* g_glyphs[128] = {0};
// g_label_shft / g_label_entr / g_label_sym / g_label_bspc — pre-rendered label bitmaps. calls: nothing.
static uint8_t* g_label_shft = nullptr;
static uint8_t* g_label_entr = nullptr;
static uint8_t* g_label_sym  = nullptr;
static uint8_t* g_label_bspc = nullptr;

// g_hint — pre-rendered "slide to start" bitmap. calls: nothing.
static uint8_t* g_hint = nullptr;

// g_buffer_count — number of video buffers (1, 2 or 3), set inside draw_white_fb0. 🖥️
static int g_buffer_count = 1;

// g_securebox_marker — filled on ENTER; SecureBox.ko scans pid 1 for it. 🔑
static volatile char g_securebox_marker[512] __attribute__((used)) = {0};

// module results, set inside draw_white_fb0 after ENTER. 🔧
static int g_modules_loaded = 0;

// gUiShownMs / gTouchOpenMs / gFirstTouchMs — ms since boot for lag debugging, -1 = never. ⏱️
static long gUiShownMs = -1, gTouchOpenMs = -1, gFirstTouchMs = -1;

// function:nowMs — milliseconds since boot (CLOCK_MONOTONIC). calls: clock_gettime.
static long nowMs(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000L + t.tv_nsec / 1000000L; }

// function:fill_black — memset full mapped fb to 0x00 (black in any bpp). calls: memset.
static void fill_black(uint8_t* fb, size_t smem) { memset(fb, 0x00, smem); }

// function:blend_color — over-blends solid color (cr,cg,cb) at coverage cov (0..1) onto one RGBA pixel. calls: nothing.
static inline void blend_color(uint8_t* px, uint8_t cr, uint8_t cg, uint8_t cb, float cov) {
    if (cov <= 0.0f) return;
    if (cov > 1.0f) cov = 1.0f;
    int a = (int)(cov * 255.0f + 0.5f);
    int inv = 255 - a;
    px[0] = (uint8_t)((cr * a + px[0] * inv) / 255);
    px[1] = (uint8_t)((cg * a + px[1] * inv) / 255);
    px[2] = (uint8_t)((cb * a + px[2] * inv) / 255);
    px[3] = 255;
}

// function:draw_filled_rounded — forward declaration (defined below draw_rect_border). calls: nothing.
static void draw_filled_rounded(uint8_t* fb, size_t smem, uint32_t fb_w, uint32_t fb_h, uint32_t px_bytes, int x0, int y0, int x1, int y1, int r, uint8_t cr, uint8_t cg, uint8_t cb);

// function:draw_rect_border — scanline hollow rounded rect (draws outer, then carves inner). calls: draw_filled_rounded.
static void draw_rect_border(uint8_t* fb, size_t smem, uint32_t fb_w, uint32_t fb_h, uint32_t px_bytes, int x0, int y0, int x1, int y1, int t, int r, uint8_t cr, uint8_t cg, uint8_t cb) {
    if (px_bytes != 4) return;
    draw_filled_rounded(fb, smem, fb_w, fb_h, px_bytes, x0, y0, x1, y1, r, cr, cg, cb);
    int ri = (r - t > 0) ? (r - t) : 0;
    draw_filled_rounded(fb, smem, fb_w, fb_h, px_bytes, x0 + t, y0 + t, x1 - t, y1 - t, ri, 0, 0, 0);
}

// function:draw_filled_rounded — scanline fill with AA only on curved-edge rows. calls: sqrtf, floorf, ceilf, blend_color.
static void draw_filled_rounded(uint8_t* fb, size_t smem, uint32_t fb_w, uint32_t fb_h, uint32_t px_bytes, int x0, int y0, int x1, int y1, int r, uint8_t cr, uint8_t cg, uint8_t cb) {
    if (px_bytes != 4 || x1 <= x0 || y1 <= y0) return;
    int h = y1 - y0;
    float rf = (float)r;
    float r2 = rf * rf;
    uint32_t solid = (0xFF << 24) | (cb << 16) | (cg << 8) | cr;
    for (int yy = 0; yy < h; yy++) {
        float dxf = 0.0f;
        if (yy < r) {
            float d = rf - (float)yy;
            dxf = rf - sqrtf(r2 - d * d);
        } else if (yy >= h - r) {
            float d = (float)yy - (float)(h - r);
            dxf = rf - sqrtf(r2 - d * d);
        }
        if (dxf < 0.0f) dxf = 0.0f;
        float left = (float)x0 + dxf;
        float right = (float)x1 - dxf;
        if (right <= left) continue;
        int iL = (int)ceilf(left);
        int iR = (int)floorf(right);
        if (iL < x0) iL = x0;
        if (iR > x1) iR = x1;
        uint8_t* rowBase = fb + (size_t)(y0 + yy) * fb_w * 4;
        if (iR > iL) {
            uint32_t* row = (uint32_t*)(rowBase + (size_t)iL * 4);
            int len = iR - iL;
            for (int i = 0; i < len; i++) row[i] = solid;
        }
        int eL = iL - 1;
        if (eL >= x0 && eL < x1 && left > (float)eL) {
            float cov = (float)(eL + 1) - left;
            if (cov > 0.0f) blend_color(rowBase + (size_t)eL * 4, cr, cg, cb, cov);
        }
        int eR = iR;
        if (eR >= x0 && eR < x1 && right < (float)(eR + 1)) {
            float cov = right - (float)eR;
            if (cov > 0.0f) blend_color(rowBase + (size_t)eR * 4, cr, cg, cb, cov);
        }
    }
}

// function:draw_arrow — black right arrow (shaft + triangle head) centered at (cx,cy). calls: draw_filled_rounded.
static void draw_arrow(uint8_t* fb, size_t smem, uint32_t fb_w, uint32_t fb_h, uint32_t px_bytes, int cx, int cy) {
    draw_filled_rounded(fb, smem, fb_w, fb_h, px_bytes, cx - 40, cy - 8, cx + 5, cy + 8, 0, 0, 0, 0);
    for (int dy = -32; dy <= 32; dy++) {
        int w = 35 * (32 - (dy < 0 ? -dy : dy)) / 32;
        draw_filled_rounded(fb, smem, fb_w, fb_h, px_bytes, cx + 5, cy + dy, cx + 5 + w, cy + dy + 1, 0, 0, 0, 0);
    }
}

// function:blit_bmp — alpha-blends a cached bitmap onto fb centered at (cx,cy). calls: nothing.
static void blit_bmp(uint8_t* fb, uint32_t fb_w, uint32_t fb_h, uint32_t px_bytes, int cx, int cy, const uint8_t* bmp, int bw, int bh) {
    if (!bmp || px_bytes != 4) return;
    int x0 = cx - bw/2;
    int y0 = cy - bh/2;
    for (int y = 0; y < bh; y++) {
        int dy = y0 + y;
        if (dy < 0 || (uint32_t)dy >= fb_h) continue;
        for (int x = 0; x < bw; x++) {
            int dx = x0 + x;
            if (dx < 0 || (uint32_t)dx >= fb_w) continue;
            const uint8_t* src = bmp + ((size_t)y * bw + x) * 4;
            uint8_t a = src[3];
            if (a == 0) continue;
            size_t off = ((size_t)dy * fb_w + dx) * 4;
            if (a == 255) { fb[off+0] = src[0]; fb[off+1] = src[1]; fb[off+2] = src[2]; fb[off+3] = 255; }
            else {
                int inv = 255 - a;
                fb[off+0] = (uint8_t)((src[0] * a + fb[off+0] * inv) / 255);
                fb[off+1] = (uint8_t)((src[1] * a + fb[off+1] * inv) / 255);
                fb[off+2] = (uint8_t)((src[2] * a + fb[off+2] * inv) / 255);
                fb[off+3] = 255;
            }
        }
    }
}

// function:init_cache — pre-renders all glyphs + 4 labels + hint once via FontEngine. calls: font_draw_text, calloc.
static void init_cache(void) {
    g_font_draw = font_draw_text;
    if (!g_font_draw) return;
    const char* chars = "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ?<>~@#&%$*!^()-_=+[]{}\\|;:'\",./";
    for (const char* p = chars; *p; p++) {
        unsigned char c = (unsigned char)*p;
        if (g_glyphs[c]) continue;
        uint8_t* bmp = (uint8_t*)calloc(GLYPH_BOX * GLYPH_BOX, 4);
        if (!bmp) continue;
        char buf[2] = {*p, 0};
        g_font_draw(g_ttf_path, GLYPH_SIZE, buf, GLYPH_BOX/2, GLYPH_BOX/2, 1, bmp, GLYPH_BOX, GLYPH_BOX, 255, 255, 255, 255);
        g_glyphs[c] = bmp;
    }
    g_label_shft = (uint8_t*)calloc(LABEL_BOX_W * LABEL_BOX_H, 4);
    g_label_entr = (uint8_t*)calloc(LABEL_BOX_W * LABEL_BOX_H, 4);
    g_label_sym  = (uint8_t*)calloc(LABEL_BOX_W * LABEL_BOX_H, 4);
    g_label_bspc = (uint8_t*)calloc(LABEL_BOX_W * LABEL_BOX_H, 4);
    if (g_label_shft) g_font_draw(g_ttf_path, LABEL_SIZE, "SHFT", LABEL_BOX_W/2, LABEL_BOX_H/2, 1, g_label_shft, LABEL_BOX_W, LABEL_BOX_H, 255, 255, 255, 255);
    if (g_label_entr) g_font_draw(g_ttf_path, LABEL_SIZE, "ENTR", LABEL_BOX_W/2, LABEL_BOX_H/2, 1, g_label_entr, LABEL_BOX_W, LABEL_BOX_H, 255, 255, 255, 255);
    if (g_label_sym)  g_font_draw(g_ttf_path, LABEL_SIZE, "SYM",  LABEL_BOX_W/2, LABEL_BOX_H/2, 1, g_label_sym,  LABEL_BOX_W, LABEL_BOX_H, 255, 255, 255, 255);
    if (g_label_bspc) g_font_draw(g_ttf_path, LABEL_SIZE, "BSPC", LABEL_BOX_W/2, LABEL_BOX_H/2, 1, g_label_bspc, LABEL_BOX_W, LABEL_BOX_H, 255, 255, 255, 255);
    g_hint = (uint8_t*)calloc(HINT_BOX_W * LABEL_BOX_H, 4);
    if (g_hint) g_font_draw(g_ttf_path, LABEL_SIZE, "slide to start", HINT_BOX_W/2, LABEL_BOX_H/2, 1, g_hint, HINT_BOX_W, LABEL_BOX_H, 110, 110, 110, 255);
}

// function:draw_keyboard — draws qwerty key borders with 10px gap from box edges. calls: draw_rect_border.
static void draw_keyboard(uint8_t* fb, size_t smem, uint32_t fb_w, uint32_t fb_h, uint32_t px_bytes, uint8_t cr, uint8_t cg) {
    int kw = 90, kw3 = 100, kh = 135, gap = 8, rgap = 8;
    int x0 = 54;
    int y = 1675;
    for (int i = 0; i < 10; i++) { int x = x0 + i * (kw + gap); draw_rect_border(fb, smem, fb_w, fb_h, px_bytes, x, y, x + kw, y + kh, 3, 8, cr, cg, 0); }
    y += kh + rgap;
    for (int i = 0; i < 10; i++) { int x = x0 + i * (kw + gap); draw_rect_border(fb, smem, fb_w, fb_h, px_bytes, x, y, x + kw, y + kh, 3, 8, cr, cg, 0); }
    y += kh + rgap;
    {
        int r3start = x0 + (972 - (9*kw3 + 8*gap)) / 2;
        for (int i = 0; i < 9; i++) { int x = r3start + i * (kw3 + gap); draw_rect_border(fb, smem, fb_w, fb_h, px_bytes, x, y, x + kw3, y + kh, 3, 8, cr, cg, 0); }
    }
    y += kh + rgap;
    {
        int sw = 139, ew = 139;
        int sx = x0;
        draw_rect_border(fb, smem, fb_w, fb_h, px_bytes, sx, y, sx + sw, y + kh, 3, 8, cr, cg, 0);
        int kx = sx + sw + gap;
        for (int i = 0; i < 7; i++) { int kxx = kx + i * (kw + gap); draw_rect_border(fb, smem, fb_w, fb_h, px_bytes, kxx, y, kxx + kw, y + kh, 3, 8, cr, cg, 0); }
        int ex = kx + 7 * (kw + gap);
        draw_rect_border(fb, smem, fb_w, fb_h, px_bytes, ex, y, ex + ew, y + kh, 3, 8, cr, cg, 0);
    }
    y += kh + rgap;
    draw_rect_border(fb, smem, fb_w, fb_h, px_bytes, x0, y, x0 + 139, y + kh, 3, 8, cr, cg, 0);
    draw_rect_border(fb, smem, fb_w, fb_h, px_bytes, x0 + 139 + gap, y, x0 + 825, y + kh, 3, 8, cr, cg, 0);
    draw_rect_border(fb, smem, fb_w, fb_h, px_bytes, x0 + 825 + gap, y, x0 + 972, y + kh, 3, 8, cr, cg, 0);
}

// function:draw_keyboard_labels — blits cached glyph bitmaps on top of keys. calls: blit_bmp.
static void draw_keyboard_labels(uint8_t* fb, uint32_t fb_w, uint32_t fb_h, uint32_t px_bytes, int shift_on, int sym_on) {
    if (!g_font_draw || px_bytes != 4) return;
    int kw = 90, kw3 = 100, kh = 135, gap = 8, rgap = 8;
    int x0 = 54;
    int y = 1675;
    const char* nums = sym_on ? "\\<>~@#&%$*" : "9123456780";
    const char* top  = sym_on ? "!@#$%^&*()" : (shift_on ? "QWERTYUIOP" : "qwertyuiop");
    const char* mid  = sym_on ? "-_=+[]{}?|" : (shift_on ? "ASDFGHJKL"  : "asdfghjkl");
    const char* bot  = sym_on ? ";:'\",./"   : (shift_on ? "ZXCVBNM"    : "zxcvbnm");
    for (int i = 0; i < 10; i++) { int cx = x0 + i * (kw + gap) + kw/2; blit_bmp(fb, fb_w, fb_h, px_bytes, cx, y + kh/2, g_glyphs[(unsigned char)nums[i]], GLYPH_BOX, GLYPH_BOX); }
    y += kh + rgap;
    for (int i = 0; i < 10; i++) { int cx = x0 + i * (kw + gap) + kw/2; blit_bmp(fb, fb_w, fb_h, px_bytes, cx, y + kh/2, g_glyphs[(unsigned char)top[i]], GLYPH_BOX, GLYPH_BOX); }
    y += kh + rgap;
    {
        int r3start = x0 + (972 - (9*kw3 + 8*gap)) / 2;
        for (int i = 0; i < 9; i++) { int cx = r3start + i * (kw3 + gap) + kw3/2; blit_bmp(fb, fb_w, fb_h, px_bytes, cx, y + kh/2, g_glyphs[(unsigned char)mid[i]], GLYPH_BOX, GLYPH_BOX); }
    }
    y += kh + rgap;
    {
        int sw = 139, ew = 139;
        int sx = x0;
        blit_bmp(fb, fb_w, fb_h, px_bytes, sx + sw/2, y + kh/2, g_label_shft, LABEL_BOX_W, LABEL_BOX_H);
        int kx = sx + sw + gap;
        for (int i = 0; i < 7; i++) { int cx = kx + i * (kw + gap) + kw/2; blit_bmp(fb, fb_w, fb_h, px_bytes, cx, y + kh/2, g_glyphs[(unsigned char)bot[i]], GLYPH_BOX, GLYPH_BOX); }
        int ex = kx + 7 * (kw + gap);
        blit_bmp(fb, fb_w, fb_h, px_bytes, ex + ew/2, y + kh/2, g_label_bspc, LABEL_BOX_W, LABEL_BOX_H);
    }
    y += kh + rgap;
    blit_bmp(fb, fb_w, fb_h, px_bytes, x0 + 139/2, y + kh/2, g_label_sym, LABEL_BOX_W, LABEL_BOX_H);
    blit_bmp(fb, fb_w, fb_h, px_bytes, x0 + 825 + 139/2 + gap, y + kh/2, g_label_entr, LABEL_BOX_W, LABEL_BOX_H);
}

// function:key_hit — returns key char (>5) or code: 1=bspc, 2=enter, 3=space, 4=shift, 5=sym, 0=none. calls: nothing.
static int key_hit(int tx, int ty, int shift_on, int sym_on) {
    int kw = 90, kw3 = 100, kh = 135, gap = 8, rgap = 8;
    int x0 = 54;
    int y = 1675;
    const char* nums = sym_on ? "\\<>~@#&%$*" : "9123456780";
    const char* top  = sym_on ? "!@#$%^&*()" : (shift_on ? "QWERTYUIOP" : "qwertyuiop");
    const char* mid  = sym_on ? "-_=+[]{}?|" : (shift_on ? "ASDFGHJKL"  : "asdfghjkl");
    const char* bot  = sym_on ? ";:'\",./"   : (shift_on ? "ZXCVBNM"    : "zxcvbnm");
    for (int i = 0; i < 10; i++) { int kx = x0 + i*(kw+gap); if (tx >= kx && tx <= kx+kw && ty >= y && ty <= y+kh) return (unsigned char)nums[i]; }
    y += kh + rgap;
    for (int i = 0; i < 10; i++) { int kx = x0 + i*(kw+gap); if (tx >= kx && tx <= kx+kw && ty >= y && ty <= y+kh) return (unsigned char)top[i]; }
    y += kh + rgap;
    { int r3start = x0 + (972 - (9*kw3 + 8*gap)) / 2; for (int i = 0; i < 9; i++) { int kx = r3start + i*(kw3+gap); if (tx >= kx && tx <= kx+kw3 && ty >= y && ty <= y+kh) return (unsigned char)mid[i]; } }
    y += kh + rgap;
    { int sw = 139; int sx = x0;
      if (tx >= sx && tx <= sx+sw && ty >= y && ty <= y+kh) return 4;
      int kx = sx + sw + gap;
      for (int i = 0; i < 7; i++) { int kxx = kx + i*(kw+gap); if (tx >= kxx && tx <= kxx+kw && ty >= y && ty <= y+kh) return (unsigned char)bot[i]; }
      int ex = kx + 7*(kw+gap);
      if (tx >= ex && tx <= ex+139 && ty >= y && ty <= y+kh) return 1;
    }
    y += kh + rgap;
    { if (tx >= x0 && tx <= x0+139 && ty >= y && ty <= y+kh) return 5;
      if (tx >= x0+139+gap && tx <= x0+825 && ty >= y && ty <= y+kh) return 3;
      if (tx >= x0+825+gap && tx <= x0+972 && ty >= y && ty <= y+kh) return 2;
    }
    return 0;
}

// function:draw_text_in_box — re-renders typed text only when it changes, then blits it. calls: g_font_draw, calloc, memset, strcmp, snprintf, blit_bmp.
static void draw_text_in_box(uint8_t* fb, uint32_t fb_w, uint32_t fb_h, uint32_t px_bytes, const char* text, int y_center) {
    if (px_bytes != 4 || !g_font_draw || !text || !text[0]) return;
    static uint8_t* cache = nullptr;
    static char cached_text[256] = {0};
    if (!cache) cache = (uint8_t*)calloc((size_t)TEXT_BOX_W * TEXT_BOX_H, 4);
    if (!cache) return;
    if (strcmp(cached_text, text) != 0) {
        memset(cache, 0, (size_t)TEXT_BOX_W * TEXT_BOX_H * 4);
        g_font_draw(g_ttf_path, 80, text, TEXT_BOX_W / 2, TEXT_BOX_H / 2, 1, cache, TEXT_BOX_W, TEXT_BOX_H, 255, 255, 255, 255);
        snprintf(cached_text, sizeof(cached_text), "%s", text);
    }
    blit_bmp(fb, fb_w, fb_h, px_bytes, (TRACK_X0 + TRACK_X1) / 2, y_center, cache, TEXT_BOX_W, TEXT_BOX_H);
}

// function:draw_booting_text — 2x supersampled big red BOOTING.... centered, 2x2 downsample for smooth edges. calls: g_font_draw, calloc, free.
static void draw_booting_text(uint8_t* fb, uint32_t fb_w, uint32_t fb_h, uint32_t px_bytes) {
    if (px_bytes != 4 || !g_font_draw) return;
    const int SS = 2;
    const int boxW = 2048;
    const int boxH = 512;
    uint8_t* tmp = (uint8_t*)calloc((size_t)boxW * boxH, 4);
    if (!tmp) {
        g_font_draw(g_ttf_path, 120, "BOOTING....", (int)fb_w/2, (int)fb_h/2, 1, fb, fb_w, fb_h, 255, 0, 0, 255);
        return;
    }
    g_font_draw(g_ttf_path, 120 * SS, "BOOTING....", boxW / 2, boxH / 2, 1, tmp, boxW, boxH, 255, 0, 0, 255);
    int dstX = (int)fb_w / 2 - boxW / (2 * SS);
    int dstY = (int)fb_h / 2 - boxH / (2 * SS);
    int outW = boxW / SS;
    int outH = boxH / SS;
    for (int y = 0; y < outH; y++) {
        int dy = dstY + y;
        if (dy < 0 || (uint32_t)dy >= fb_h) continue;
        for (int x = 0; x < outW; x++) {
            int dx = dstX + x;
            if (dx < 0 || (uint32_t)dx >= fb_w) continue;
            int sx = x * SS;
            int sy = y * SS;
            uint32_t sumA = 0;
            for (int j = 0; j < SS; j++) {
                const uint8_t* srow = tmp + ((size_t)(sy + j) * boxW + sx) * 4;
                for (int i = 0; i < SS; i++) {
                    sumA += srow[i * 4 + 3];
                }
            }
            uint8_t ta = (uint8_t)(sumA / (SS * SS));
            if (ta == 0) continue;
            uint8_t* d = fb + ((size_t)dy * fb_w + dx) * 4;
            int inv = 255 - ta;
            d[0] = (uint8_t)((255 * ta + d[0] * inv) / 255);
            d[1] = (uint8_t)((d[1] * inv) / 255);
            d[2] = (uint8_t)((d[2] * inv) / 255);
            d[3] = 255;
        }
    }
    free(tmp);
}

// function:draw_white_fb0 — waits for touch, then slider+keyboard UI; ENTER shows BOOTING on all buffers, loads /admin.modules, holds 90 frames. calls: open, ioctl, mmap, init_cache, read, key_hit, load_admin_modules, snprintf, draw_*, nanosleep, munmap, close, clock_gettime.
static int draw_white_fb0(void) {
    int fd = open(FB0_PATH, O_RDWR);
    if (fd < 0) return -errno;
    struct fb_fix_screeninfo finfo;
    struct fb_var_screeninfo vinfo;
    if (ioctl(fd, FBIOGET_FSCREENINFO, &finfo) != 0) { int e = errno; close(fd); return -e; }
    if (ioctl(fd, FBIOGET_VSCREENINFO, &vinfo) != 0) { int e = errno; close(fd); return -e; }

    uint32_t px_bytes = vinfo.bits_per_pixel / 8;
    if (px_bytes == 0) px_bytes = 4;
    uint32_t fb_w = vinfo.xres;
    uint32_t fb_h = vinfo.yres;
    if (fb_w == 0) fb_w = 1080;
    if (fb_h == 0) fb_h = 2460;

    g_buffer_count = 1;
    for (uint32_t n = 3; n >= 2 && g_buffer_count == 1; n--) {
        struct fb_var_screeninfo vinfo_try = vinfo;
        vinfo_try.yres_virtual = fb_h * n;
        vinfo_try.yoffset = 0;
        vinfo_try.activate = FB_ACTIVATE_NOW;
        if (ioctl(fd, FBIOPUT_VSCREENINFO, &vinfo_try) != 0 || vinfo_try.yres_virtual != fb_h * n) continue;
        if (ioctl(fd, FBIOGET_FSCREENINFO, &finfo) != 0 || finfo.smem_len < (size_t)finfo.line_length * fb_h * n) continue;
        vinfo = vinfo_try;
        g_buffer_count = (int)n;
    }
    if (g_buffer_count == 1) {
        vinfo.yres_virtual = fb_h;
        vinfo.yoffset = 0;
        vinfo.activate = FB_ACTIVATE_NOW;
        ioctl(fd, FBIOPUT_VSCREENINFO, &vinfo);
    }

    if (ioctl(fd, FBIOGET_FSCREENINFO, &finfo) != 0) { int e = errno; close(fd); return -e; }

    size_t smem = finfo.smem_len;
    if (smem == 0) { close(fd); return -EINVAL; }
    uint32_t stride_px = finfo.line_length / px_bytes;
    if (stride_px == 0) stride_px = fb_w;
    size_t buf_size = (size_t)stride_px * fb_h * px_bytes;
    if (buf_size > smem) buf_size = smem;

    void* fb = mmap(nullptr, smem, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (fb == MAP_FAILED) { int e = errno; close(fd); return -e; }

    uint8_t* base = (uint8_t*)fb;
    uint8_t* back = base;
    if (g_buffer_count > 1) {
        back = base + ((size_t)((vinfo.yoffset + fb_h) % (g_buffer_count * fb_h)) * stride_px * px_bytes);
    }

    int tfd = -1;
    uint32_t dw = stride_px;
    uint32_t dh = fb_h;

    init_cache();

    struct timespec frame_ts = {0, 11111000};
    int cur_slot = 0;
    int slot_x[10] = {0}, slot_y[10] = {0};
    int touch_down = 0;
    int grab = 0;
    int grab_dx = 0;
    int thumb_x0 = THUMB_X_MIN;
    int track_y0 = TRACK_Y0;
    int moving = 0;
    int move_from = 0;
    int move_to = 0;
    struct timespec move_t0;
    int big_appearing = 0;
    int big_alpha = 0;
    struct timespec big_t0;
    int fading = 0;
    int thumb_hidden = 0;
    struct timespec fade_t0;
    int shift_on = 1;
    int auto_shift = 1;
    int sym_on = 0;
    int slot_new[10] = {0};
    int booting = 0;
    char text_buf[256] = {0};
    int text_len = 0;

    while ((tfd = open(TOUCH_PATH, O_RDONLY | O_NONBLOCK)) < 0) nanosleep(&frame_ts, nullptr);
    gTouchOpenMs = nowMs();

    while (1) {
        struct input_event ev;
        while (read(tfd, &ev, sizeof(ev)) == (ssize_t)sizeof(ev)) {
            if (gFirstTouchMs < 0) gFirstTouchMs = nowMs();
            if (ev.type == EV_SYN && ev.code == SYN_REPORT) {
                for (int sl = 0; sl < 10; sl++) {
                    if (!slot_new[sl]) continue;
                    slot_new[sl] = 0;
                    if (big_alpha <= 0 || booting) continue;
                    int tx = slot_x[sl], ty = slot_y[sl];
                    int k = key_hit(tx, ty, shift_on, sym_on);
                    if (k == 4) { shift_on = !shift_on; auto_shift = 0; }
                    else if (k == 5) sym_on = !sym_on;
                    else if (k == 1) { if (text_len > 0) text_buf[--text_len] = 0; }
                    else if (k == 2) {
                        if (text_len > 0) {
                            snprintf((char*)g_securebox_marker, sizeof(g_securebox_marker),
                                     "%s%s%s", SECUREBOX_MARKER_START, text_buf, SECUREBOX_MARKER_END);
                            text_len = 0;
                            text_buf[0] = 0;
                            booting = 1;
                        }
                    }
                    else if (k == 3) { if (text_len < 255) { text_buf[text_len++] = ' '; text_buf[text_len] = 0; } }
                    else if (k > 5) {
                        if (text_len < 255) { text_buf[text_len++] = (char)k; text_buf[text_len] = 0; }
                        if (auto_shift && shift_on) { shift_on = 0; auto_shift = 0; }
                    }
                }
            } else if (ev.type == EV_ABS) {
                if (ev.code == ABS_MT_SLOT) {
                    if (ev.value >= 0 && ev.value < 10) cur_slot = ev.value;
                } else if (ev.code == ABS_MT_TRACKING_ID) {
                    if (ev.value >= 0) slot_new[cur_slot] = 1;
                } else if (ev.code == ABS_MT_POSITION_X) {
                    slot_x[cur_slot] = ev.value;
                } else if (ev.code == ABS_MT_POSITION_Y) {
                    slot_y[cur_slot] = ev.value;
                }
            } else if (ev.type == EV_KEY && ev.code == BTN_TOUCH) {
                if (ev.value == 1) touch_down = 1;
                else if (ev.value == 0) touch_down = 0;
            }
        }

        if (booting) break;

        if (touch_down && !grab && !thumb_hidden) {
            int tx = slot_x[cur_slot], ty = slot_y[cur_slot];
            if (ty >= TRACK_Y0 && ty <= TRACK_Y1 && tx >= TRACK_X0 && tx <= TRACK_X1) {
                grab = 1;
                if (tx >= thumb_x0 && tx <= thumb_x0 + THUMB_W) grab_dx = tx - thumb_x0;
                else grab_dx = THUMB_W / 2;
            }
        }
        if (!touch_down && grab) {
            grab = 0;
            if (thumb_x0 >= THUMB_X_MAX) { fading = 1; clock_gettime(CLOCK_MONOTONIC, &fade_t0); }
            else thumb_x0 = THUMB_X_MIN;
        }
        if (grab) {
            int want = slot_x[cur_slot] - grab_dx;
            if (want < THUMB_X_MIN) want = THUMB_X_MIN;
            if (want > THUMB_X_MAX) want = THUMB_X_MAX;
            thumb_x0 = want;
        }

        int span = THUMB_X_MAX - THUMB_X_MIN;
        int pos = thumb_x0 - THUMB_X_MIN;
        uint8_t cr = (uint8_t)((pos * 255) / span);
        uint8_t cg = (uint8_t)(255 - ((pos * 255) / span));
        uint8_t tr = cg, tg = cr;

        if (fading) {
            struct timespec tnow;
            clock_gettime(CLOCK_MONOTONIC, &tnow);
            long el = (tnow.tv_sec - fade_t0.tv_sec) * 1000L + (tnow.tv_nsec - fade_t0.tv_nsec) / 1000000L;
            if (el >= FADE_MS) { fading = 0; thumb_hidden = 1; moving = 1; move_from = track_y0; move_to = (int)(dh - (TRACK_Y1 - TRACK_Y0)) / 2; clock_gettime(CLOCK_MONOTONIC, &move_t0); }
            else {
                int f = (int)(((FADE_MS - el) * 255) / FADE_MS);
                tr = (uint8_t)((tr * f) / 255);
                tg = (uint8_t)((tg * f) / 255);
            }
        }

        if (moving) {
            struct timespec tnow;
            clock_gettime(CLOCK_MONOTONIC, &tnow);
            long el = (tnow.tv_sec - move_t0.tv_sec) * 1000L + (tnow.tv_nsec - move_t0.tv_nsec) / 1000000L;
            if (el >= FADE_MS) { track_y0 = move_to; moving = 0; big_appearing = 1; clock_gettime(CLOCK_MONOTONIC, &big_t0); }
            else {
                int dy = move_to - move_from;
                track_y0 = move_from + (int)((dy * el) / FADE_MS);
            }
        }

        if (big_appearing) {
            struct timespec tnow;
            clock_gettime(CLOCK_MONOTONIC, &tnow);
            long el = (tnow.tv_sec - big_t0.tv_sec) * 1000L + (tnow.tv_nsec - big_t0.tv_nsec) / 1000000L;
            if (el >= FADE_MS) { big_alpha = 255; big_appearing = 0; }
            else big_alpha = (int)((el * 255) / FADE_MS);
        }

        fill_black(back, buf_size);
        draw_rect_border(back, buf_size, dw, dh, px_bytes, TRACK_X0, track_y0, TRACK_X1, track_y0 + (TRACK_Y1 - TRACK_Y0), TRACK_BORDER, TRACK_RADIUS, cr, cg, 0);
        if (!thumb_hidden) {
            if (!fading) blit_bmp(back, dw, dh, px_bytes, (TRACK_X0 + TRACK_X1) / 2, (TRACK_Y0 + TRACK_Y1) / 2, g_hint, HINT_BOX_W, LABEL_BOX_H);
            draw_filled_rounded(back, buf_size, dw, dh, px_bytes, thumb_x0, THUMB_Y0, thumb_x0 + THUMB_W, THUMB_Y1, THUMB_RADIUS, tr, tg, 0);
            draw_arrow(back, buf_size, dw, dh, px_bytes, thumb_x0 + THUMB_W / 2, (THUMB_Y0 + THUMB_Y1) / 2);
        }
        if (big_alpha > 0) {
            uint8_t br = (uint8_t)((cr * big_alpha) / 255);
            uint8_t bg = (uint8_t)((cg * big_alpha) / 255);
            draw_rect_border(back, buf_size, dw, dh, px_bytes, BIG_X0, BIG_Y0, BIG_X1, BIG_Y1, BIG_BORDER, BIG_RADIUS, br, bg, 0);
            draw_keyboard(back, buf_size, dw, dh, px_bytes, br, bg);
            draw_keyboard_labels(back, dw, dh, px_bytes, shift_on, sym_on);
        }
        if (thumb_hidden && text_len > 0) {
            draw_text_in_box(back, dw, dh, px_bytes, text_buf, track_y0 + (TRACK_Y1 - TRACK_Y0) / 2);
        }

        if (g_buffer_count > 1) {
            int zero = 0;
            ioctl(fd, FBIO_WAITFORVSYNC, &zero);
            int next_offset = (int)vinfo.yoffset + (int)fb_h;
            if (next_offset >= (int)(g_buffer_count * (int)fb_h)) next_offset = 0;
            vinfo.yoffset = next_offset;
            ioctl(fd, FBIOPAN_DISPLAY, &vinfo);
            back = base + ((size_t)((vinfo.yoffset + fb_h) % (g_buffer_count * fb_h)) * stride_px * px_bytes);
        } else {
            ioctl(fd, FBIOPAN_DISPLAY, &vinfo);
        }

        if (gUiShownMs < 0) gUiShownMs = nowMs();
        nanosleep(&frame_ts, nullptr);
    }

    if (booting) {
        for (int i = 0; i < g_buffer_count; i++) {
            uint8_t* buf = base + (size_t)i * fb_h * stride_px * px_bytes;
            fill_black(buf, buf_size);
            draw_booting_text(buf, dw, dh, px_bytes);
        }
        ioctl(fd, FBIOPAN_DISPLAY, &vinfo);
        struct timespec mts = {0, 100 * 1000000L};
        nanosleep(&mts, nullptr);
        load_admin_modules();
        g_modules_loaded = 1;
        for (int f = 0; f < BOOTING_FRAMES; f++) {
            int zero = 0;
            ioctl(fd, FBIO_WAITFORVSYNC, &zero);
            vinfo.yoffset = (f % g_buffer_count) * fb_h;
            ioctl(fd, FBIOPAN_DISPLAY, &vinfo);
        }
    }

    close(tfd);
    munmap(fb, smem);
    close(fd);
    return 0;
}

// function:mount_dev_tmpfs — mounts fresh tmpfs on DEV_ROOT, mode 0755. returns 0 or -errno. calls: mount.
static int mount_dev_tmpfs(void) {
    if (mount("tmpfs", DEV_ROOT, "tmpfs", 0, "mode=0755") == 0) return 0;
    return -errno;
}

// function:make_device_nodes — mkdir graphics+input, mknod fb0 (29:0) and event0..6 (13:64..70), chmod each. returns error count. calls: mkdir, chmod, mknod, snprintf.
static int make_device_nodes(void) {
    int errors = 0;
    if (mkdir(DEV_ROOT "/graphics", 0755) != 0 && errno != EEXIST) errors++;
    if (mkdir(DEV_ROOT "/input",    0755) != 0 && errno != EEXIST) errors++;
    chmod(DEV_ROOT "/graphics", 0755);
    chmod(DEV_ROOT "/input",    0755);
    if (mknod(FB0_PATH, S_IFCHR | 0660, makedev(29, 0)) != 0 && errno != EEXIST) errors++;
    chmod(FB0_PATH, 0660);
    for (int i = 0; i <= 6; i++) {
        char p[64];
        snprintf(p, sizeof(p), DEV_ROOT "/input/event%d", i);
        if (mknod(p, S_IFCHR | 0660, makedev(13, 64 + i)) != 0 && errno != EEXIST) errors++;
        chmod(p, 0660);
    }
    return errors;
}

// function:verify_nodes — stat fb0 + event0..6, return count of missing nodes. calls: stat, snprintf.
static int verify_nodes(void) {
    int missing = 0;
    struct stat st;
    if (stat(FB0_PATH, &st) != 0) missing++;
    for (int i = 0; i <= 6; i++) {
        char p[64];
        snprintf(p, sizeof(p), DEV_ROOT "/input/event%d", i);
        if (stat(p, &st) != 0) missing++;
    }
    return missing;
}

// function:unmount_dev — unmount DEV_ROOT. returns 0 or -errno. calls: umount.
static int unmount_dev(void) {
    if (umount(DEV_ROOT) == 0) return 0;
    return -errno;
}

// function:spawn_marker — fork; child re-execv's /init with argv[0]="success" argv[1]=log, pauses forever. parent returns. calls: fork, execv, set_name, pause.
static void spawn_marker(const char* log) {
    pid_t pid = fork();
    if (pid == 0) {
        char* const args[] = { (char*)"success", (char*)log, nullptr };
        execv("/init", args);
        set_name("success");
        for (;;) pause();
    }
}

// function:main — success mode: set comm, pause forever, log in cmdline. init mode: mount+mknod+verify+slider keyboard UI (modules load inside draw_white_fb0 after ENTER+text); log modules, umount /dev, build log, fork success, execv real init. calls: mount_dev_tmpfs, make_device_nodes, verify_nodes, draw_white_fb0, unmount_dev, spawn_marker, execv, log_kmsg.
int main(int argc, char** argv) {
    // ===== SUCCESS MODE — log lives in /proc/self/cmdline, sits paused =====
    if (argc >= 1 && argv[0] && strcmp(argv[0], "success") == 0) {
        set_name("success");
        log_kmsg("success: log in /proc/self/cmdline, paused forever\n");
        for (;;) pause();
    }

    // ===== INIT MODE — the real PID 1 job =====
    char result[2048];
    size_t off = 0;

    time_t now = time(nullptr);
    struct tm tm_now;
    localtime_r(&now, &tm_now);
    char ts[64];
    strftime(ts, sizeof(ts), "%Y-%m-%d %H:%M:%S", &tm_now);
    off += snprintf(result + off, sizeof(result) - off, "[fakeinit] %s epoch=%ld\n", ts, (long)now);

    int rc_mount = mount_dev_tmpfs();
    off += snprintf(result + off, sizeof(result) - off, "mount /dev tmpfs: %s (%d)\n",
                    rc_mount == 0 ? "ok" : "failed", rc_mount);

    int node_err = make_device_nodes();
    off += snprintf(result + off, sizeof(result) - off, "mknod nodes: %s (%d errors)\n",
                    node_err == 0 ? "all ok" : "some failed", node_err);

    int missing = verify_nodes();
    off += snprintf(result + off, sizeof(result) - off, "verify nodes: %s (%d missing)\n",
                    missing == 0 ? "all exist" : "some missing", missing);

    int rc_draw = draw_white_fb0();
    off += snprintf(result + off, sizeof(result) - off, "fb0 draw: %s (%d) buffers=%d\n",
                    rc_draw == 0 ? "ok slider" : "failed", rc_draw, g_buffer_count);

    off += snprintf(result + off, sizeof(result) - off, "UI shown: %ld ms\nevent4 opened: %ld ms\nfirst touch event: %ld ms\n",
                    gUiShownMs, gTouchOpenMs, gFirstTouchMs);

    if (g_modules_loaded) {
        off += snprintf(result + off, sizeof(result) - off, "modules: total=%d failed=%d\n",
                        g_mod_total, g_mod_failed);
    } else {
        off += snprintf(result + off, sizeof(result) - off, "modules: not loaded (no input)\n");
    }

    int rc_umount = unmount_dev();
    off += snprintf(result + off, sizeof(result) - off, "umount /dev: %s (%d)\n",
                    rc_umount == 0 ? "ok" : "failed", rc_umount);

    if (off >= sizeof(result)) off = sizeof(result) - 1;
    result[off] = '\0';

    char kmsg[160];
    snprintf(kmsg, sizeof(kmsg), "fakeinit: log %zu bytes, forking success\n", off);
    log_kmsg(kmsg);

    spawn_marker(result);

    char* const args[] = { (char*)"/system/bin/init", nullptr };
    execv("/system/bin/init", args);

    log_kmsg("fakeinit: execv /system/bin/init failed\n");
    return 1;
}