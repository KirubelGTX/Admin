// Encoder.cc — UIMD helper lib wrapping vendored x265 HEVC encoder.
// Exports 3 C functions UIMDStream dlopens at runtime (names kept as kvz_enc_* for compat):
//   kvz_enc_create(w,h,fps,bitrate) -> handle or NULL
//   kvz_enc_feed(handle,rgba,pts,cb,user) -> 1 ok, 0 fail
//   kvz_enc_destroy(handle) -> flushes + frees
// RGBA→YUV420 (BT.601) done here per frame. x265 preset=ultrafast+zerolatency.
// Direct link to libx265.a — no MediaCodec, no FFmpeg wrapper, no Kvazaar.

#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <vector>

#include "x265.h"

// typedef:kvz_enc_cb — output callback, matches UIMDStream's encoder_output_cb signature.
typedef void (*kvz_enc_cb)(const uint8_t* data, size_t len, int isKey, uint64_t pts, void* user);

// struct:X265Wrap — handle payload: encoder + param + reusable picture + YUV buffers + merged NAL buffer.
struct X265Wrap {
    x265_encoder*         enc;
    x265_param*           param;
    x265_picture*         pic;
    int                   w;
    int                   h;
    std::vector<uint8_t>  ybuf;
    std::vector<uint8_t>  ubuf;
    std::vector<uint8_t>  vbuf;
    std::vector<uint8_t>  merged;
};

// function:rgba_to_yuv420 — BT.601 integer convert tight RGBA (w*h*4) to planar Y/U/V using given strides. calls: nothing.
static void rgba_to_yuv420(const uint8_t* rgba, int w, int h,
                           uint8_t* y, int yStride,
                           uint8_t* u, int uStride,
                           uint8_t* v, int vStride) {
    for (int j = 0; j < h; j++) {
        const uint8_t* row = rgba + (size_t)j * w * 4;
        uint8_t* yrow = y + (size_t)j * yStride;
        for (int i = 0; i < w; i++) {
            int r = row[i*4+0], g = row[i*4+1], b = row[i*4+2];
            int Y = ((66*r + 129*g + 25*b + 128) >> 8) + 16;
            yrow[i] = (uint8_t)(Y < 0 ? 0 : (Y > 255 ? 255 : Y));
        }
    }
    for (int j = 0; j < h/2; j++) {
        uint8_t* urow = u + (size_t)j * uStride;
        uint8_t* vrow = v + (size_t)j * vStride;
        for (int i = 0; i < w/2; i++) {
            const uint8_t* p = rgba + ((size_t)(j*2) * w + (i*2)) * 4;
            int r = p[0], g = p[1], b = p[2];
            int U = ((-38*r - 74*g + 112*b + 128) >> 8) + 128;
            int V = ((112*r - 94*g - 18*b + 128) >> 8) + 128;
            urow[i] = (uint8_t)(U < 0 ? 0 : (U > 255 ? 255 : U));
            vrow[i] = (uint8_t)(V < 0 ? 0 : (V > 255 ? 255 : V));
        }
    }
}

// function:kvz_enc_create — opens x265 encoder (ultrafast + zerolatency), preallocates picture + YUV buffers. returns handle or NULL. calls: x265_param_alloc, x265_param_default_preset, x265_encoder_open, malloc, x265_picture_init.
extern "C" void* kvz_enc_create(int w, int h, int fps, int bitrate) {
    if (w < 8 || h < 8 || fps <= 0 || bitrate <= 0) return nullptr;
    if ((w & 7) || (h & 7)) { fprintf(stderr, "[Encoder] w/h must be multiple of 8\n"); return nullptr; }

    x265_param* param = x265_param_alloc();
    if (!param) return nullptr;

    if (x265_param_default_preset(param, "ultrafast", "zerolatency") < 0) {
        fprintf(stderr, "[Encoder] x265 preset ultrafast/zerolatency failed\n");
        x265_param_free(param);
        return nullptr;
    }

    param->sourceWidth    = w;
    param->sourceHeight   = h;
    param->fpsNum         = fps;
    param->fpsDenom       = 1;
    param->internalCsp    = X265_CSP_I420;
    param->bRepeatHeaders = 1;
    param->bAnnexB        = 1;
    param->logLevel       = X265_LOG_NONE;

    param->rc.rateControlMode = X265_RC_ABR;
    param->rc.bitrate         = bitrate / 1000; // x265 wants kbps

    x265_encoder* enc = x265_encoder_open(param);
    if (!enc) {
        fprintf(stderr, "[Encoder] x265_encoder_open failed %dx%d@%dfps %dkbps\n",
                w, h, fps, bitrate / 1000);
        x265_param_free(param);
        return nullptr;
    }

    X265Wrap* wrap = new X265Wrap();
    wrap->enc   = enc;
    wrap->param = param;
    wrap->w     = w;
    wrap->h     = h;
    wrap->ybuf.resize((size_t)w * h);
    wrap->ubuf.resize((size_t)(w/2) * (h/2));
    wrap->vbuf.resize((size_t)(w/2) * (h/2));

    wrap->pic = (x265_picture*)malloc(sizeof(x265_picture));
    if (!wrap->pic) {
        x265_encoder_close(enc);
        x265_param_free(param);
        delete wrap;
        return nullptr;
    }
    x265_picture_init(param, wrap->pic);
    wrap->pic->planes[0] = wrap->ybuf.data();
    wrap->pic->planes[1] = wrap->ubuf.data();
    wrap->pic->planes[2] = wrap->vbuf.data();
    wrap->pic->stride[0] = w;
    wrap->pic->stride[1] = w / 2;
    wrap->pic->stride[2] = w / 2;

    fprintf(stderr, "[Encoder] x265 ready %dx%d@%dfps bitrate=%d preset=ultrafast+zerolatency\n",
            w, h, fps, bitrate);
    return (void*)wrap;
}

// function:kvz_enc_feed — converts one RGBA frame to YUV420, encodes via x265, merges NAL units, calls cb. returns 1 ok, 0 fail. calls: rgba_to_yuv420, x265_encoder_encode.
extern "C" int kvz_enc_feed(void* handle, const uint8_t* rgba, uint64_t pts, kvz_enc_cb cb, void* user) {
    if (!handle || !rgba) return 0;
    X265Wrap* wrap = (X265Wrap*)handle;

    rgba_to_yuv420(rgba, wrap->w, wrap->h,
                   wrap->ybuf.data(), wrap->w,
                   wrap->ubuf.data(), wrap->w / 2,
                   wrap->vbuf.data(), wrap->w / 2);

    wrap->pic->pts = (int64_t)pts;

    x265_nal* nals = nullptr;
    uint32_t  nnal = 0;
    int ret = x265_encoder_encode(wrap->enc, &nals, &nnal, wrap->pic, nullptr);
    if (ret < 0) {
        fprintf(stderr, "[Encoder] x265_encoder_encode failed ret=%d\n", ret);
        return 0;
    }
    if (nnal == 0 || !nals) return 1;

    wrap->merged.clear();
    size_t total = 0;
    for (uint32_t i = 0; i < nnal; i++) total += nals[i].sizeBytes;
    wrap->merged.reserve(total);
    int isKey = 0;
    for (uint32_t i = 0; i < nnal; i++) {
        wrap->merged.insert(wrap->merged.end(),
                            nals[i].payload, nals[i].payload + nals[i].sizeBytes);
        uint32_t t = nals[i].type;
        if (t == 32 || t == 33 || t == 34 || (t >= 16 && t <= 21)) isKey = 1;
    }

    if (cb && !wrap->merged.empty()) {
        cb(wrap->merged.data(), wrap->merged.size(), isKey, pts, user);
    }
    return 1;
}

// function:kvz_enc_destroy — flushes x265 pipeline with NULL pic per docs, frees picture/encoder/param/handle. calls: x265_encoder_encode, x265_encoder_close, x265_param_free.
extern "C" void kvz_enc_destroy(void* handle) {
    if (!handle) return;
    X265Wrap* wrap = (X265Wrap*)handle;

    for (;;) {
        x265_nal* nals = nullptr;
        uint32_t  nnal = 0;
        int ret = x265_encoder_encode(wrap->enc, &nals, &nnal, nullptr, nullptr);
        if (ret <= 0 || nnal == 0) break;
    }

    if (wrap->pic)   { free(wrap->pic); wrap->pic = nullptr; }
    if (wrap->enc)   { x265_encoder_close(wrap->enc); wrap->enc = nullptr; }
    if (wrap->param) { x265_param_free(wrap->param); wrap->param = nullptr; }
    delete wrap;
    fprintf(stderr, "[Encoder] x265 destroyed\n");
}