#include "euimage_internal.h"

#include <limits.h>
#include <math.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "stb_image.h"
#include "stb_image_write.h"
#include "stb_image_resize2.h"

#include "webp/decode.h"
#include "webp/encode.h"

#ifndef EUIMAGE_VERSION_STR
#define EUIMAGE_VERSION_STR "0.1.1-dev"
#endif

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#define EUIMG_ERRMSG_CAP 512

struct euimg_image {
    int      w;
    int      h;
    uint8_t *pixels;
};

typedef struct {
    char errmsg[EUIMG_ERRMSG_CAP];
} euimg_tls_t;

/*
 * Per-thread diagnostic state.
 *
 * On Windows, use native Win32 TLS (TlsAlloc/TlsGetValue/TlsSetValue) +
 * DllMain(DLL_THREAD_DETACH) instead of _Thread_local so MinGW 'posix'
 * toolchains (e.g. GitHub windows-latest) never pull in libwinpthread-1.dll
 * via emutls (see [EINS-013] / [RISK-070]).
 */
#if defined(_WIN32)
  #ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
  #endif
  #include <windows.h>

  static DWORD       g_tls_index = TLS_OUT_OF_INDEXES;
  static euimg_tls_t g_tls_fallback;

  BOOL WINAPI DllMain(HINSTANCE hinst, DWORD reason, LPVOID reserved) {
      (void)hinst;
      (void)reserved;
      if (reason == DLL_PROCESS_ATTACH) {
          g_tls_index = TlsAlloc();
      } else if (reason == DLL_THREAD_DETACH) {
          if (g_tls_index != TLS_OUT_OF_INDEXES) {
              euimg_tls_t *p = (euimg_tls_t *)TlsGetValue(g_tls_index);
              if (p != NULL) {
                  HeapFree(GetProcessHeap(), 0, p);
                  TlsSetValue(g_tls_index, NULL);
              }
          }
      } else if (reason == DLL_PROCESS_DETACH) {
          if (g_tls_index != TLS_OUT_OF_INDEXES) {
              euimg_tls_t *p = (euimg_tls_t *)TlsGetValue(g_tls_index);
              if (p != NULL) {
                  HeapFree(GetProcessHeap(), 0, p);
              }
              TlsFree(g_tls_index);
              g_tls_index = TLS_OUT_OF_INDEXES;
          }
      }
      return TRUE;
  }

  static euimg_tls_t *euimg_tls(void) {
      if (g_tls_index == TLS_OUT_OF_INDEXES) {
          return &g_tls_fallback;
      }
      euimg_tls_t *p = (euimg_tls_t *)TlsGetValue(g_tls_index);
      if (p == NULL) {
          p = (euimg_tls_t *)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(euimg_tls_t));
          if (p == NULL) {
              return &g_tls_fallback;
          }
          TlsSetValue(g_tls_index, p);
      }
      return p;
  }
#else
  static _Thread_local euimg_tls_t g_tls_state;

  static euimg_tls_t *euimg_tls(void) {
      return &g_tls_state;
  }
#endif

EUIMG_HIDDEN void euimg_set_error_internal(const char *msg) {
    euimg_tls_t *tls = euimg_tls();
    if (msg != NULL && msg[0] != '\0') {
        size_t len = strlen(msg);
        if (len >= EUIMG_ERRMSG_CAP) {
            len = EUIMG_ERRMSG_CAP - 1;
        }
        memcpy(tls->errmsg, msg, len);
        tls->errmsg[len] = '\0';
    } else {
        tls->errmsg[0] = '\0';
    }
}

/* UTF-8 -> UTF-16 file opener for Windows; standard fopen on POSIX. */
#if defined(_WIN32)
EUIMG_HIDDEN FILE *euimg_fopen_utf8(const char *path, const char *mode) {
    if (path == NULL || mode == NULL) {
        return NULL;
    }
    int wpath_len = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, NULL, 0);
    UINT cp = CP_UTF8;
    DWORD flags = MB_ERR_INVALID_CHARS;
    if (wpath_len <= 0) {
        cp = CP_ACP;
        flags = 0;
        wpath_len = MultiByteToWideChar(cp, flags, path, -1, NULL, 0);
        if (wpath_len <= 0) {
            return NULL;
        }
    }
    wchar_t *wpath = (wchar_t *)malloc((size_t)wpath_len * sizeof(wchar_t));
    if (wpath == NULL) {
        return NULL;
    }
    MultiByteToWideChar(cp, flags, path, -1, wpath, wpath_len);

    wchar_t wmode[16];
    int i = 0;
    while (mode[i] != '\0' && i < 15) {
        wmode[i] = (wchar_t)(unsigned char)mode[i];
        i++;
    }
    wmode[i] = L'\0';

    FILE *fp = _wfopen(wpath, wmode);
    free(wpath);
    return fp;
}
#else
EUIMG_HIDDEN FILE *euimg_fopen_utf8(const char *path, const char *mode) {
    if (path == NULL || mode == NULL) {
        return NULL;
    }
    return fopen(path, mode);
}
#endif

EUIMG_HIDDEN int euimg_read_file_bytes(const char *path, uint8_t **out_buf, size_t *out_len) {
    *out_buf = NULL;
    *out_len = 0;
    if (path == NULL || path[0] == '\0') {
        euimg_set_error_internal("empty file path");
        return 0;
    }
    FILE *fp = euimg_fopen_utf8(path, "rb");
    if (fp == NULL) {
        euimg_set_error_internal("failed to open file for reading");
        return 0;
    }

    size_t cap = 4096;
    size_t len = 0;
    uint8_t *buf = (uint8_t *)malloc(cap);
    if (buf == NULL) {
        fclose(fp);
        euimg_set_error_internal("out of memory reading file");
        return 0;
    }

    for (;;) {
        if (len == cap) {
            if (cap > (SIZE_MAX / 2u)) {
                free(buf);
                fclose(fp);
                euimg_set_error_internal("file too large");
                return 0;
            }
            size_t next_cap = cap * 2u;
            uint8_t *next_buf = (uint8_t *)realloc(buf, next_cap);
            if (next_buf == NULL) {
                free(buf);
                fclose(fp);
                euimg_set_error_internal("out of memory reading file");
                return 0;
            }
            buf = next_buf;
            cap = next_cap;
        }
        size_t n = fread(buf + len, 1, cap - len, fp);
        len += n;
        if (n == 0) {
            if (ferror(fp)) {
                free(buf);
                fclose(fp);
                euimg_set_error_internal("I/O error reading file");
                return 0;
            }
            break;
        }
    }
    fclose(fp);

    if (len == 0) {
        free(buf);
        euimg_set_error_internal("file is empty");
        return 0;
    }

    *out_buf = buf;
    *out_len = len;
    return 1;
}

/* Atomic decompression bomb limits (default 16384 x 16384, [RISK-073]) */
static atomic_int g_max_width  = EUIMG_DEFAULT_MAX_WIDTH;
static atomic_int g_max_height = EUIMG_DEFAULT_MAX_HEIGHT;

static int euimg_check_dims(int w, int h, size_t *out_bytes) {
    if (w <= 0 || h <= 0) {
        euimg_set_error_internal("image dimensions must be positive");
        return 0;
    }
    int max_w = atomic_load_explicit(&g_max_width, memory_order_relaxed);
    int max_h = atomic_load_explicit(&g_max_height, memory_order_relaxed);
    if (w > max_w || h > max_h) {
        euimg_set_error_internal("image dimensions exceed max_dimensions limit");
        return 0;
    }
    if (w > (INT_MAX / 4)) {
        euimg_set_error_internal("image stride overflow");
        return 0;
    }
    if ((size_t)w > (SIZE_MAX / 4u) / (size_t)h) {
        euimg_set_error_internal("image byte size overflow");
        return 0;
    }
    if (out_bytes != NULL) {
        *out_bytes = (size_t)w * (size_t)h * 4u;
    }
    return 1;
}

static euimg_image_t *euimg_alloc_with_pixels(int w, int h, uint8_t *pixels) {
    euimg_image_t *img = (euimg_image_t *)malloc(sizeof(euimg_image_t));
    if (img == NULL) {
        free(pixels);
        euimg_set_error_internal("out of memory allocating image handle");
        return NULL;
    }
    img->w = w;
    img->h = h;
    img->pixels = pixels;
    euimg_clear_error();
    return img;
}

static euimg_image_t *euimg_commit_result(euimg_image_t *img, int new_w, int new_h,
                                          uint8_t *new_pixels, int in_place) {
    if (in_place) {
        free(img->pixels);
        img->w = new_w;
        img->h = new_h;
        img->pixels = new_pixels;
        euimg_clear_error();
        return img;
    }
    return euimg_alloc_with_pixels(new_w, new_h, new_pixels);
}

static uint8_t euimg_clamp_u8_double(double v) {
    if (v <= 0.0) {
        return 0;
    }
    if (v >= 255.0) {
        return 255;
    }
    return (uint8_t)(v + 0.5);
}

static int euimg_is_webp_bytes(const uint8_t *data, size_t len) {
    return data != NULL && len >= 12 &&
           memcmp(data, "RIFF", 4) == 0 &&
           memcmp(data + 8, "WEBP", 4) == 0;
}

/* ---- Diagnostics & global configuration ---- */

const char *euimg_version(void) {
    (void)WebPGetDecoderVersion();
    (void)WebPGetEncoderVersion();
    return EUIMAGE_VERSION_STR;
}

const char *euimg_last_error(void) {
    return euimg_tls()->errmsg;
}

void euimg_clear_error(void) {
    euimg_tls()->errmsg[0] = '\0';
}

int euimg_set_max_dimensions(int max_w, int max_h) {
    if (max_w <= 0 || max_h <= 0) {
        euimg_set_error_internal("max dimensions must be positive");
        return 0;
    }
    atomic_store_explicit(&g_max_width, max_w, memory_order_relaxed);
    atomic_store_explicit(&g_max_height, max_h, memory_order_relaxed);
    euimg_clear_error();
    return 1;
}

void euimg_get_max_dimensions(int *out_w, int *out_h) {
    if (out_w != NULL) {
        *out_w = atomic_load_explicit(&g_max_width, memory_order_relaxed);
    }
    if (out_h != NULL) {
        *out_h = atomic_load_explicit(&g_max_height, memory_order_relaxed);
    }
}

/* ---- Lifecycle, loading, probing & saving ---- */

euimg_image_t *euimg_create(int w, int h, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    size_t byte_sz = 0;
    if (!euimg_check_dims(w, h, &byte_sz)) {
        return NULL;
    }
    uint8_t *pixels = (uint8_t *)malloc(byte_sz);
    if (pixels == NULL) {
        euimg_set_error_internal("out of memory allocating image pixels");
        return NULL;
    }
    if (r == g && g == b && b == a) {
        memset(pixels, r, byte_sz);
    } else {
        size_t n = (size_t)w * (size_t)h;
        for (size_t i = 0; i < n; i++) {
            size_t off = i * 4u;
            pixels[off + 0] = r;
            pixels[off + 1] = g;
            pixels[off + 2] = b;
            pixels[off + 3] = a;
        }
    }
    return euimg_alloc_with_pixels(w, h, pixels);
}

euimg_image_t *euimg_clone(const euimg_image_t *img) {
    if (img == NULL || img->pixels == NULL) {
        euimg_set_error_internal("euimg_clone: NULL image handle");
        return NULL;
    }
    size_t byte_sz = 0;
    if (!euimg_check_dims(img->w, img->h, &byte_sz)) {
        return NULL;
    }
    uint8_t *copy = (uint8_t *)malloc(byte_sz);
    if (copy == NULL) {
        euimg_set_error_internal("euimg_clone: out of memory");
        return NULL;
    }
    memcpy(copy, img->pixels, byte_sz);
    return euimg_alloc_with_pixels(img->w, img->h, copy);
}

static euimg_image_t *euimg_transpose_internal(euimg_image_t *img, int in_place) {
    int nw = img->h;
    int nh = img->w;
    size_t byte_sz = 0;
    if (!euimg_check_dims(nw, nh, &byte_sz)) {
        return NULL;
    }
    uint8_t *dst = (uint8_t *)malloc(byte_sz);
    if (dst == NULL) {
        euimg_set_error_internal("out of memory");
        return NULL;
    }
    for (int y = 0; y < nh; y++) {
        for (int x = 0; x < nw; x++) {
            const uint8_t *sp = img->pixels + ((size_t)x * (size_t)img->w + (size_t)y) * 4u;
            uint8_t       *dp = dst + ((size_t)y * (size_t)nw + (size_t)x) * 4u;
            memcpy(dp, sp, 4);
        }
    }
    return euimg_commit_result(img, nw, nh, dst, in_place);
}

static euimg_image_t *euimg_transverse_internal(euimg_image_t *img, int in_place) {
    int nw = img->h;
    int nh = img->w;
    size_t byte_sz = 0;
    if (!euimg_check_dims(nw, nh, &byte_sz)) {
        return NULL;
    }
    uint8_t *dst = (uint8_t *)malloc(byte_sz);
    if (dst == NULL) {
        euimg_set_error_internal("out of memory");
        return NULL;
    }
    for (int y = 0; y < nh; y++) {
        for (int x = 0; x < nw; x++) {
            int sx = img->w - 1 - y;
            int sy = img->h - 1 - x;
            const uint8_t *sp = img->pixels + ((size_t)sy * (size_t)img->w + (size_t)sx) * 4u;
            uint8_t       *dp = dst + ((size_t)y * (size_t)nw + (size_t)x) * 4u;
            memcpy(dp, sp, 4);
        }
    }
    return euimg_commit_result(img, nw, nh, dst, in_place);
}

static euimg_image_t *euimg_apply_exif_orientation(euimg_image_t *img, int ori) {
    switch (ori) {
        case 2: return euimg_flip_h(img, 1);
        case 3: return euimg_rotate_180(img, 1);
        case 4: return euimg_flip_v(img, 1);
        case 5: return euimg_transpose_internal(img, 1);
        case 6: return euimg_rotate_90(img, 1);
        case 7: return euimg_transverse_internal(img, 1);
        case 8: return euimg_rotate_270(img, 1);
        case 1:
        default:
            return img;
    }
}

euimg_image_t *euimg_load_mem(const uint8_t *data, size_t len, int auto_orient) {
    if (data == NULL || len == 0) {
        euimg_set_error_internal("euimg_load_mem: empty or NULL buffer");
        return NULL;
    }

    euimg_image_t *img = NULL;

    if (euimg_is_webp_bytes(data, len)) {
        WebPBitstreamFeatures feat;
        if (WebPGetFeatures(data, len, &feat) != VP8_STATUS_OK) {
            euimg_set_error_internal("invalid or truncated WebP header");
            return NULL;
        }
        size_t byte_sz = 0;
        if (!euimg_check_dims(feat.width, feat.height, &byte_sz)) {
            return NULL;
        }
        uint8_t *pixels = (uint8_t *)malloc(byte_sz);
        if (pixels == NULL) {
            euimg_set_error_internal("out of memory decoding WebP");
            return NULL;
        }
        if (WebPDecodeRGBAInto(data, len, pixels, byte_sz, feat.width * 4) == NULL) {
            free(pixels);
            euimg_set_error_internal("WebP decode failed");
            return NULL;
        }
        img = euimg_alloc_with_pixels(feat.width, feat.height, pixels);
        if (img == NULL) {
            return NULL;
        }
    } else {
        if (len > (size_t)INT_MAX) {
            euimg_set_error_internal("input buffer exceeds 2 GiB limit");
            return NULL;
        }
        int pw = 0, ph = 0, pcomp = 0;
        if (!stbi_info_from_memory(data, (int)len, &pw, &ph, &pcomp)) {
            const char *reason = stbi_failure_reason();
            euimg_set_error_internal((reason != NULL && reason[0] != '\0') ? reason : "unsupported or corrupt image");
            return NULL;
        }
        size_t byte_sz = 0;
        if (!euimg_check_dims(pw, ph, &byte_sz)) {
            return NULL;
        }
        int dw = 0, dh = 0, dcomp = 0;
        uint8_t *pixels = stbi_load_from_memory(data, (int)len, &dw, &dh, &dcomp, 4);
        if (pixels == NULL) {
            const char *reason = stbi_failure_reason();
            euimg_set_error_internal((reason != NULL && reason[0] != '\0') ? reason : "image decode failed");
            return NULL;
        }
        if (!euimg_check_dims(dw, dh, &byte_sz)) {
            stbi_image_free(pixels);
            return NULL;
        }
        img = euimg_alloc_with_pixels(dw, dh, pixels);
        if (img == NULL) {
            return NULL;
        }
    }

    if (auto_orient != 0) {
        int ori = euimg_exif_get_orientation_mem(data, len);
        if (ori >= 2 && ori <= 8) {
            euimg_image_t *oriented = euimg_apply_exif_orientation(img, ori);
            if (oriented == NULL) {
                euimg_free(img);
                return NULL;
            }
            img = oriented;
        }
    }

    euimg_clear_error();
    return img;
}

euimg_image_t *euimg_load(const char *path, int auto_orient) {
    uint8_t *buf = NULL;
    size_t len = 0;
    if (!euimg_read_file_bytes(path, &buf, &len)) {
        return NULL;
    }
    euimg_image_t *img = euimg_load_mem(buf, len, auto_orient);
    free(buf);
    return img;
}

euimg_image_t *euimg_load_hdr_mem(const uint8_t *data, size_t len, float exposure, int tonemap_op) {
    if (data == NULL || len == 0) {
        euimg_set_error_internal("euimg_load_hdr_mem: empty or NULL buffer");
        return NULL;
    }
    if (!isfinite(exposure) || exposure <= 0.0f) {
        euimg_set_error_internal("HDR exposure must be positive and finite");
        return NULL;
    }
    if (tonemap_op != EUIMG_TONEMAP_ACES && tonemap_op != EUIMG_TONEMAP_REINHARD) {
        euimg_set_error_internal("invalid HDR tone mapping operator");
        return NULL;
    }
    if (len > (size_t)INT_MAX) {
        euimg_set_error_internal("input buffer exceeds 2 GiB limit");
        return NULL;
    }
    if (!stbi_is_hdr_from_memory(data, (int)len)) {
        euimg_set_error_internal("input is not a valid Radiance HDR stream");
        return NULL;
    }

    int pw = 0, ph = 0, pcomp = 0;
    if (!stbi_info_from_memory(data, (int)len, &pw, &ph, &pcomp)) {
        const char *reason = stbi_failure_reason();
        euimg_set_error_internal((reason != NULL && reason[0] != '\0') ? reason : "invalid HDR header");
        return NULL;
    }
    size_t byte_sz = 0;
    if (!euimg_check_dims(pw, ph, &byte_sz)) {
        return NULL;
    }

    int dw = 0, dh = 0, dcomp = 0;
    float *hdr = stbi_loadf_from_memory(data, (int)len, &dw, &dh, &dcomp, 4);
    if (hdr == NULL) {
        const char *reason = stbi_failure_reason();
        euimg_set_error_internal((reason != NULL && reason[0] != '\0') ? reason : "HDR decode failed");
        return NULL;
    }
    if (!euimg_check_dims(dw, dh, &byte_sz)) {
        stbi_image_free(hdr);
        return NULL;
    }

    uint8_t *out = (uint8_t *)malloc(byte_sz);
    if (out == NULL) {
        stbi_image_free(hdr);
        euimg_set_error_internal("out of memory allocating HDR output");
        return NULL;
    }

    size_t npixels = (size_t)dw * (size_t)dh;
    for (size_t i = 0; i < npixels; i++) {
        size_t base = i * 4u;
        for (int c = 0; c < 3; c++) {
            float v = hdr[base + (size_t)c];
            double vd;
            if (isnan(v) || v < 0.0f) {
                vd = 0.0;
            } else if (isinf(v)) {
                vd = 1.0e9;
            } else {
                vd = (double)v * (double)exposure;
            }

            double mapped;
            if (isinf(vd) && vd > 0.0) {
                mapped = 1.0;
            } else if (tonemap_op == EUIMG_TONEMAP_ACES) {
                mapped = (vd * (2.51 * vd + 0.03)) / (vd * (2.43 * vd + 0.59) + 0.14);
            } else {
                mapped = vd / (1.0 + vd);
            }
            if (!isfinite(mapped) || mapped < 0.0) {
                mapped = 0.0;
            } else if (mapped > 1.0) {
                mapped = 1.0;
            }

            double srgb = (mapped <= 0.0031308)
                ? (12.92 * mapped)
                : (1.055 * pow(mapped, 1.0 / 2.4) - 0.055);
            out[base + (size_t)c] = euimg_clamp_u8_double(srgb * 255.0);
        }

        float a = hdr[base + 3u];
        if (!isfinite(a)) {
            a = 1.0f;
        } else if (a < 0.0f) {
            a = 0.0f;
        } else if (a > 1.0f) {
            a = 1.0f;
        }
        out[base + 3u] = (uint8_t)(a * 255.0f + 0.5f);
    }

    stbi_image_free(hdr);
    return euimg_alloc_with_pixels(dw, dh, out);
}

euimg_image_t *euimg_load_hdr(const char *path, float exposure, int tonemap_op) {
    uint8_t *buf = NULL;
    size_t len = 0;
    if (!euimg_read_file_bytes(path, &buf, &len)) {
        return NULL;
    }
    euimg_image_t *img = euimg_load_hdr_mem(buf, len, exposure, tonemap_op);
    free(buf);
    return img;
}

int euimg_probe_mem(const uint8_t *data, size_t len, int *out_w, int *out_h,
                    int *out_channels, int *out_is_hdr) {
    if (data == NULL || len == 0) {
        euimg_set_error_internal("euimg_probe_mem: empty or NULL buffer");
        return 0;
    }
    if (euimg_is_webp_bytes(data, len)) {
        WebPBitstreamFeatures feat;
        if (WebPGetFeatures(data, len, &feat) != VP8_STATUS_OK ||
            feat.width <= 0 || feat.height <= 0) {
            euimg_set_error_internal("invalid WebP header");
            return 0;
        }
        if (out_w != NULL)        *out_w = feat.width;
        if (out_h != NULL)        *out_h = feat.height;
        if (out_channels != NULL) *out_channels = feat.has_alpha ? 4 : 3;
        if (out_is_hdr != NULL)   *out_is_hdr = 0;
        euimg_clear_error();
        return 1;
    }
    if (len > (size_t)INT_MAX) {
        euimg_set_error_internal("input buffer exceeds 2 GiB limit");
        return 0;
    }
    int w = 0, h = 0, comp = 0;
    if (!stbi_info_from_memory(data, (int)len, &w, &h, &comp) || w <= 0 || h <= 0) {
        const char *reason = stbi_failure_reason();
        euimg_set_error_internal((reason != NULL && reason[0] != '\0') ? reason : "unrecognized image format");
        return 0;
    }
    if (out_w != NULL)        *out_w = w;
    if (out_h != NULL)        *out_h = h;
    if (out_channels != NULL) *out_channels = comp;
    if (out_is_hdr != NULL)   *out_is_hdr = stbi_is_hdr_from_memory(data, (int)len) ? 1 : 0;
    euimg_clear_error();
    return 1;
}

int euimg_probe(const char *path, int *out_w, int *out_h, int *out_channels, int *out_is_hdr) {
    uint8_t *buf = NULL;
    size_t len = 0;
    if (!euimg_read_file_bytes(path, &buf, &len)) {
        return 0;
    }
    int ok = euimg_probe_mem(buf, len, out_w, out_h, out_channels, out_is_hdr);
    free(buf);
    return ok;
}

void euimg_free(euimg_image_t *img) {
    if (img == NULL) {
        return;
    }
    free(img->pixels);
    free(img);
}

int euimg_width(const euimg_image_t *img) {
    return (img != NULL) ? img->w : 0;
}

int euimg_height(const euimg_image_t *img) {
    return (img != NULL) ? img->h : 0;
}

/* ---- Saving / Encoding ---- */

typedef struct {
    uint8_t *data;
    size_t   len;
    size_t   cap;
    int      oom;
} euimg_mem_sink_t;

static void euimg_stbi_write_cb(void *context, void *chunk, int size) {
    euimg_mem_sink_t *sink = (euimg_mem_sink_t *)context;
    if (sink->oom || size <= 0) {
        return;
    }
    size_t add = (size_t)size;
    if (sink->len > SIZE_MAX - add) {
        sink->oom = 1;
        return;
    }
    size_t need = sink->len + add;
    if (need > sink->cap) {
        size_t next_cap = (sink->cap == 0) ? 4096u : sink->cap;
        while (next_cap < need) {
            if (next_cap > SIZE_MAX / 2u) {
                next_cap = need;
                break;
            }
            next_cap *= 2u;
        }
        uint8_t *next_data = (uint8_t *)realloc(sink->data, next_cap);
        if (next_data == NULL) {
            sink->oom = 1;
            return;
        }
        sink->data = next_data;
        sink->cap = next_cap;
    }
    memcpy(sink->data + sink->len, chunk, add);
    sink->len += add;
}

static int euimg_ascii_ieq(const char *a, const char *b) {
    while (*a != '\0' && *b != '\0') {
        char ca = *a++;
        char cb = *b++;
        if (ca >= 'A' && ca <= 'Z') ca = (char)(ca + ('a' - 'A'));
        if (cb >= 'A' && cb <= 'Z') cb = (char)(cb + ('a' - 'A'));
        if (ca != cb) {
            return 0;
        }
    }
    return *a == '\0' && *b == '\0';
}

static int euimg_infer_format_from_path(const char *path) {
    if (path == NULL) {
        return 0;
    }
    const char *dot = strrchr(path, '.');
    if (dot == NULL) {
        return 0;
    }
    if (euimg_ascii_ieq(dot, ".png"))  return EUIMG_FMT_PNG;
    if (euimg_ascii_ieq(dot, ".jpg"))  return EUIMG_FMT_JPEG;
    if (euimg_ascii_ieq(dot, ".jpeg")) return EUIMG_FMT_JPEG;
    if (euimg_ascii_ieq(dot, ".webp")) return EUIMG_FMT_WEBP;
    if (euimg_ascii_ieq(dot, ".bmp"))  return EUIMG_FMT_BMP;
    if (euimg_ascii_ieq(dot, ".tga"))  return EUIMG_FMT_TGA;
    return 0;
}

int euimg_save_mem(const euimg_image_t *img, int fmt, int quality,
                   uint8_t **out_data, size_t *out_len) {
    if (out_data == NULL || out_len == NULL) {
        euimg_set_error_internal("euimg_save_mem: NULL output pointer");
        return 0;
    }
    *out_data = NULL;
    *out_len = 0;

    if (img == NULL || img->pixels == NULL || img->w <= 0 || img->h <= 0) {
        euimg_set_error_internal("euimg_save_mem: invalid image handle");
        return 0;
    }
    if (quality < 0 || quality > 100) {
        euimg_set_error_internal("quality must be in range 0..100");
        return 0;
    }

    if (fmt == EUIMG_FMT_WEBP || fmt == EUIMG_FMT_WEBP_LOSSLESS) {
        uint8_t *webp_buf = NULL;
        size_t webp_len = 0;
        if (fmt == EUIMG_FMT_WEBP_LOSSLESS) {
            webp_len = WebPEncodeLosslessRGBA(img->pixels, img->w, img->h,
                                              img->w * 4, &webp_buf);
        } else {
            int q = (quality == 0) ? 85 : quality;
            webp_len = WebPEncodeRGBA(img->pixels, img->w, img->h,
                                      img->w * 4, (float)q, &webp_buf);
        }
        if (webp_len == 0 || webp_buf == NULL) {
            if (webp_buf != NULL) {
                WebPFree(webp_buf);
            }
            euimg_set_error_internal("WebP encode failed");
            return 0;
        }
        uint8_t *copy = (uint8_t *)malloc(webp_len);
        if (copy == NULL) {
            WebPFree(webp_buf);
            euimg_set_error_internal("out of memory copying WebP output");
            return 0;
        }
        memcpy(copy, webp_buf, webp_len);
        WebPFree(webp_buf);
        *out_data = copy;
        *out_len = webp_len;
        euimg_clear_error();
        return 1;
    }

    euimg_mem_sink_t sink;
    memset(&sink, 0, sizeof(sink));
    int ok = 0;

    switch (fmt) {
        case EUIMG_FMT_PNG:
            ok = stbi_write_png_to_func(euimg_stbi_write_cb, &sink,
                                        img->w, img->h, 4, img->pixels, img->w * 4);
            break;
        case EUIMG_FMT_JPEG: {
            int q = (quality == 0) ? 90 : quality;
            ok = stbi_write_jpg_to_func(euimg_stbi_write_cb, &sink,
                                        img->w, img->h, 4, img->pixels, q);
            break;
        }
        case EUIMG_FMT_BMP:
            ok = stbi_write_bmp_to_func(euimg_stbi_write_cb, &sink,
                                        img->w, img->h, 4, img->pixels);
            break;
        case EUIMG_FMT_TGA:
            ok = stbi_write_tga_to_func(euimg_stbi_write_cb, &sink,
                                        img->w, img->h, 4, img->pixels);
            break;
        default:
            euimg_set_error_internal("unsupported output image format");
            return 0;
    }

    if (!ok || sink.oom || sink.data == NULL || sink.len == 0) {
        free(sink.data);
        euimg_set_error_internal("image encode failed");
        return 0;
    }

    *out_data = sink.data;
    *out_len = sink.len;
    euimg_clear_error();
    return 1;
}

int euimg_save(const euimg_image_t *img, const char *path, int fmt, int quality) {
    if (path == NULL || path[0] == '\0') {
        euimg_set_error_internal("euimg_save: empty path");
        return 0;
    }
    int resolved_fmt = fmt;
    if (resolved_fmt == EUIMG_FMT_AUTO) {
        resolved_fmt = euimg_infer_format_from_path(path);
        if (resolved_fmt == 0) {
            euimg_set_error_internal("cannot infer image format from file extension");
            return 0;
        }
    }

    uint8_t *buf = NULL;
    size_t len = 0;
    if (!euimg_save_mem(img, resolved_fmt, quality, &buf, &len)) {
        return 0;
    }

    FILE *fp = euimg_fopen_utf8(path, "wb");
    if (fp == NULL) {
        euimg_free_mem(buf);
        euimg_set_error_internal("failed to open output file for writing");
        return 0;
    }
    size_t written = fwrite(buf, 1, len, fp);
    int close_rc = fclose(fp);
    euimg_free_mem(buf);

    if (written != len || close_rc != 0) {
        euimg_set_error_internal("failed writing encoded image to disk");
        return 0;
    }
    euimg_clear_error();
    return 1;
}

void euimg_free_mem(void *ptr) {
    free(ptr);
}

/* ---- Geometry & filters (strong exception safety) ---- */

euimg_image_t *euimg_crop(euimg_image_t *img, int x, int y, int w, int h, int in_place) {
    if (img == NULL || img->pixels == NULL) {
        euimg_set_error_internal("euimg_crop: NULL image handle");
        return NULL;
    }
    if (x < 0 || y < 0 || w <= 0 || h <= 0 || x > img->w - w || y > img->h - h) {
        euimg_set_error_internal("euimg_crop: crop rectangle out of bounds");
        return NULL;
    }
    size_t byte_sz = 0;
    if (!euimg_check_dims(w, h, &byte_sz)) {
        return NULL;
    }
    uint8_t *dst = (uint8_t *)malloc(byte_sz);
    if (dst == NULL) {
        euimg_set_error_internal("euimg_crop: out of memory");
        return NULL;
    }
    size_t row_bytes = (size_t)w * 4u;
    for (int row = 0; row < h; row++) {
        const uint8_t *sp = img->pixels + ((size_t)(y + row) * (size_t)img->w + (size_t)x) * 4u;
        uint8_t       *dp = dst + (size_t)row * row_bytes;
        memcpy(dp, sp, row_bytes);
    }
    return euimg_commit_result(img, w, h, dst, in_place);
}

euimg_image_t *euimg_resize(euimg_image_t *img, int new_w, int new_h, int in_place) {
    if (img == NULL || img->pixels == NULL) {
        euimg_set_error_internal("euimg_resize: NULL image handle");
        return NULL;
    }
    size_t byte_sz = 0;
    if (!euimg_check_dims(new_w, new_h, &byte_sz)) {
        return NULL;
    }
    uint8_t *dst = (uint8_t *)malloc(byte_sz);
    if (dst == NULL) {
        euimg_set_error_internal("euimg_resize: out of memory");
        return NULL;
    }
    if (stbir_resize_uint8_srgb(img->pixels, img->w, img->h, img->w * 4,
                                dst, new_w, new_h, new_w * 4, STBIR_RGBA) == NULL) {
        free(dst);
        euimg_set_error_internal("euimg_resize: resize failed");
        return NULL;
    }
    return euimg_commit_result(img, new_w, new_h, dst, in_place);
}

euimg_image_t *euimg_thumbnail(euimg_image_t *img, int max_w, int max_h, int in_place) {
    if (img == NULL || img->pixels == NULL) {
        euimg_set_error_internal("euimg_thumbnail: NULL image handle");
        return NULL;
    }
    if (max_w <= 0 || max_h <= 0) {
        euimg_set_error_internal("euimg_thumbnail: max dimensions must be positive");
        return NULL;
    }
    if (img->w <= max_w && img->h <= max_h) {
        if (in_place) {
            euimg_clear_error();
            return img;
        }
        return euimg_clone(img);
    }

    double sx = (double)max_w / (double)img->w;
    double sy = (double)max_h / (double)img->h;
    double scale = (sx < sy) ? sx : sy;
    int tw = (int)lround((double)img->w * scale);
    int th = (int)lround((double)img->h * scale);
    if (tw < 1) tw = 1;
    if (th < 1) th = 1;
    if (tw > max_w) tw = max_w;
    if (th > max_h) th = max_h;

    return euimg_resize(img, tw, th, in_place);
}

euimg_image_t *euimg_fit_cover(euimg_image_t *img, int target_w, int target_h, int in_place) {
    if (img == NULL || img->pixels == NULL) {
        euimg_set_error_internal("euimg_fit_cover: NULL image handle");
        return NULL;
    }
    size_t byte_sz = 0;
    if (!euimg_check_dims(target_w, target_h, &byte_sz)) {
        return NULL;
    }

    double src_aspect = (double)img->w / (double)img->h;
    double dst_aspect = (double)target_w / (double)target_h;
    int crop_x = 0, crop_y = 0, crop_w = img->w, crop_h = img->h;

    if (src_aspect > dst_aspect) {
        crop_w = (int)lround((double)img->h * dst_aspect);
        if (crop_w < 1) crop_w = 1;
        if (crop_w > img->w) crop_w = img->w;
        crop_x = (img->w - crop_w) / 2;
    } else if (src_aspect < dst_aspect) {
        crop_h = (int)lround((double)img->w / dst_aspect);
        if (crop_h < 1) crop_h = 1;
        if (crop_h > img->h) crop_h = img->h;
        crop_y = (img->h - crop_h) / 2;
    }

    uint8_t *dst = (uint8_t *)malloc(byte_sz);
    if (dst == NULL) {
        euimg_set_error_internal("euimg_fit_cover: out of memory");
        return NULL;
    }
    const uint8_t *src_sub = img->pixels + ((size_t)crop_y * (size_t)img->w + (size_t)crop_x) * 4u;
    if (stbir_resize_uint8_srgb(src_sub, crop_w, crop_h, img->w * 4,
                                dst, target_w, target_h, target_w * 4, STBIR_RGBA) == NULL) {
        free(dst);
        euimg_set_error_internal("euimg_fit_cover: resize failed");
        return NULL;
    }
    return euimg_commit_result(img, target_w, target_h, dst, in_place);
}

euimg_image_t *euimg_rotate_90(euimg_image_t *img, int in_place) {
    if (img == NULL || img->pixels == NULL) {
        euimg_set_error_internal("euimg_rotate_90: NULL image handle");
        return NULL;
    }
    int nw = img->h;
    int nh = img->w;
    size_t byte_sz = 0;
    if (!euimg_check_dims(nw, nh, &byte_sz)) {
        return NULL;
    }
    uint8_t *dst = (uint8_t *)malloc(byte_sz);
    if (dst == NULL) {
        euimg_set_error_internal("euimg_rotate_90: out of memory");
        return NULL;
    }
    for (int y = 0; y < nh; y++) {
        for (int x = 0; x < nw; x++) {
            int sx = y;
            int sy = img->h - 1 - x;
            const uint8_t *sp = img->pixels + ((size_t)sy * (size_t)img->w + (size_t)sx) * 4u;
            uint8_t       *dp = dst + ((size_t)y * (size_t)nw + (size_t)x) * 4u;
            memcpy(dp, sp, 4);
        }
    }
    return euimg_commit_result(img, nw, nh, dst, in_place);
}

euimg_image_t *euimg_rotate_180(euimg_image_t *img, int in_place) {
    if (img == NULL || img->pixels == NULL) {
        euimg_set_error_internal("euimg_rotate_180: NULL image handle");
        return NULL;
    }
    size_t byte_sz = 0;
    if (!euimg_check_dims(img->w, img->h, &byte_sz)) {
        return NULL;
    }
    uint8_t *dst = (uint8_t *)malloc(byte_sz);
    if (dst == NULL) {
        euimg_set_error_internal("euimg_rotate_180: out of memory");
        return NULL;
    }
    for (int y = 0; y < img->h; y++) {
        int sy = img->h - 1 - y;
        for (int x = 0; x < img->w; x++) {
            int sx = img->w - 1 - x;
            const uint8_t *sp = img->pixels + ((size_t)sy * (size_t)img->w + (size_t)sx) * 4u;
            uint8_t       *dp = dst + ((size_t)y * (size_t)img->w + (size_t)x) * 4u;
            memcpy(dp, sp, 4);
        }
    }
    return euimg_commit_result(img, img->w, img->h, dst, in_place);
}

euimg_image_t *euimg_rotate_270(euimg_image_t *img, int in_place) {
    if (img == NULL || img->pixels == NULL) {
        euimg_set_error_internal("euimg_rotate_270: NULL image handle");
        return NULL;
    }
    int nw = img->h;
    int nh = img->w;
    size_t byte_sz = 0;
    if (!euimg_check_dims(nw, nh, &byte_sz)) {
        return NULL;
    }
    uint8_t *dst = (uint8_t *)malloc(byte_sz);
    if (dst == NULL) {
        euimg_set_error_internal("euimg_rotate_270: out of memory");
        return NULL;
    }
    for (int y = 0; y < nh; y++) {
        for (int x = 0; x < nw; x++) {
            int sx = img->w - 1 - y;
            int sy = x;
            const uint8_t *sp = img->pixels + ((size_t)sy * (size_t)img->w + (size_t)sx) * 4u;
            uint8_t       *dp = dst + ((size_t)y * (size_t)nw + (size_t)x) * 4u;
            memcpy(dp, sp, 4);
        }
    }
    return euimg_commit_result(img, nw, nh, dst, in_place);
}

static void euimg_sample_rgba_or_bg(const euimg_image_t *img, int x, int y,
                                    uint8_t bg_r, uint8_t bg_g, uint8_t bg_b, uint8_t bg_a,
                                    double out[4]) {
    if (x >= 0 && x < img->w && y >= 0 && y < img->h) {
        const uint8_t *p = img->pixels + ((size_t)y * (size_t)img->w + (size_t)x) * 4u;
        out[0] = (double)p[0];
        out[1] = (double)p[1];
        out[2] = (double)p[2];
        out[3] = (double)p[3];
    } else {
        out[0] = (double)bg_r;
        out[1] = (double)bg_g;
        out[2] = (double)bg_b;
        out[3] = (double)bg_a;
    }
}

euimg_image_t *euimg_rotate(euimg_image_t *img, double angle_deg,
                            uint8_t bg_r, uint8_t bg_g, uint8_t bg_b, uint8_t bg_a,
                            int in_place) {
    if (img == NULL || img->pixels == NULL) {
        euimg_set_error_internal("euimg_rotate: NULL image handle");
        return NULL;
    }
    if (!isfinite(angle_deg)) {
        euimg_set_error_internal("euimg_rotate: angle must be finite");
        return NULL;
    }

    double rad = angle_deg * (M_PI / 180.0);
    double cs = cos(rad);
    double sn = sin(rad);

    double fw = (double)img->w;
    double fh = (double)img->h;
    double bw = fabs(fw * cs) + fabs(fh * sn);
    double bh = fabs(fw * sn) + fabs(fh * cs);
    if (!isfinite(bw) || !isfinite(bh) || bw > (double)INT_MAX || bh > (double)INT_MAX) {
        euimg_set_error_internal("euimg_rotate: rotated dimensions overflow");
        return NULL;
    }

    int nw = (int)ceil(bw - 1e-9);
    int nh = (int)ceil(bh - 1e-9);
    if (nw < 1) nw = 1;
    if (nh < 1) nh = 1;

    size_t byte_sz = 0;
    if (!euimg_check_dims(nw, nh, &byte_sz)) {
        return NULL;
    }
    uint8_t *dst = (uint8_t *)malloc(byte_sz);
    if (dst == NULL) {
        euimg_set_error_internal("euimg_rotate: out of memory");
        return NULL;
    }

    double cx_src = (fw - 1.0) * 0.5;
    double cy_src = (fh - 1.0) * 0.5;
    double cx_dst = ((double)nw - 1.0) * 0.5;
    double cy_dst = ((double)nh - 1.0) * 0.5;

    for (int dy = 0; dy < nh; dy++) {
        double dy_c = (double)dy - cy_dst;
        for (int dx = 0; dx < nw; dx++) {
            double dx_c = (double)dx - cx_dst;
            double sx = cx_src + dx_c * cs + dy_c * sn;
            double sy = cy_src - dx_c * sn + dy_c * cs;

            uint8_t *dp = dst + ((size_t)dy * (size_t)nw + (size_t)dx) * 4u;
            if (sx <= -1.0 || sx >= fw || sy <= -1.0 || sy >= fh) {
                dp[0] = bg_r;
                dp[1] = bg_g;
                dp[2] = bg_b;
                dp[3] = bg_a;
                continue;
            }

            int x0 = (int)floor(sx);
            int y0 = (int)floor(sy);
            double fx = sx - (double)x0;
            double fy = sy - (double)y0;

            double p00[4], p10[4], p01[4], p11[4];
            euimg_sample_rgba_or_bg(img, x0,     y0,     bg_r, bg_g, bg_b, bg_a, p00);
            euimg_sample_rgba_or_bg(img, x0 + 1, y0,     bg_r, bg_g, bg_b, bg_a, p10);
            euimg_sample_rgba_or_bg(img, x0,     y0 + 1, bg_r, bg_g, bg_b, bg_a, p01);
            euimg_sample_rgba_or_bg(img, x0 + 1, y0 + 1, bg_r, bg_g, bg_b, bg_a, p11);

            double w00 = (1.0 - fx) * (1.0 - fy);
            double w10 = fx * (1.0 - fy);
            double w01 = (1.0 - fx) * fy;
            double w11 = fx * fy;

            for (int c = 0; c < 4; c++) {
                double val = p00[c] * w00 + p10[c] * w10 + p01[c] * w01 + p11[c] * w11;
                dp[c] = euimg_clamp_u8_double(val);
            }
        }
    }

    return euimg_commit_result(img, nw, nh, dst, in_place);
}

euimg_image_t *euimg_flip_h(euimg_image_t *img, int in_place) {
    if (img == NULL || img->pixels == NULL) {
        euimg_set_error_internal("euimg_flip_h: NULL image handle");
        return NULL;
    }
    size_t byte_sz = 0;
    if (!euimg_check_dims(img->w, img->h, &byte_sz)) {
        return NULL;
    }
    uint8_t *dst = (uint8_t *)malloc(byte_sz);
    if (dst == NULL) {
        euimg_set_error_internal("euimg_flip_h: out of memory");
        return NULL;
    }
    for (int y = 0; y < img->h; y++) {
        const uint8_t *srow = img->pixels + (size_t)y * (size_t)img->w * 4u;
        uint8_t       *drow = dst + (size_t)y * (size_t)img->w * 4u;
        for (int x = 0; x < img->w; x++) {
            memcpy(drow + (size_t)x * 4u, srow + (size_t)(img->w - 1 - x) * 4u, 4);
        }
    }
    return euimg_commit_result(img, img->w, img->h, dst, in_place);
}

euimg_image_t *euimg_flip_v(euimg_image_t *img, int in_place) {
    if (img == NULL || img->pixels == NULL) {
        euimg_set_error_internal("euimg_flip_v: NULL image handle");
        return NULL;
    }
    size_t byte_sz = 0;
    if (!euimg_check_dims(img->w, img->h, &byte_sz)) {
        return NULL;
    }
    uint8_t *dst = (uint8_t *)malloc(byte_sz);
    if (dst == NULL) {
        euimg_set_error_internal("euimg_flip_v: out of memory");
        return NULL;
    }
    size_t row_bytes = (size_t)img->w * 4u;
    for (int y = 0; y < img->h; y++) {
        const uint8_t *srow = img->pixels + (size_t)(img->h - 1 - y) * row_bytes;
        uint8_t       *drow = dst + (size_t)y * row_bytes;
        memcpy(drow, srow, row_bytes);
    }
    return euimg_commit_result(img, img->w, img->h, dst, in_place);
}

euimg_image_t *euimg_paste(euimg_image_t *dst, const euimg_image_t *src,
                           int dst_x, int dst_y, double opacity, int in_place) {
    if (dst == NULL || dst->pixels == NULL || src == NULL || src->pixels == NULL) {
        euimg_set_error_internal("euimg_paste: NULL image handle");
        return NULL;
    }
    if (!isfinite(opacity) || opacity < 0.0 || opacity > 1.0) {
        euimg_set_error_internal("euimg_paste: opacity must be in range 0.0..1.0");
        return NULL;
    }
    size_t byte_sz = 0;
    if (!euimg_check_dims(dst->w, dst->h, &byte_sz)) {
        return NULL;
    }
    uint8_t *out = (uint8_t *)malloc(byte_sz);
    if (out == NULL) {
        euimg_set_error_internal("euimg_paste: out of memory");
        return NULL;
    }
    memcpy(out, dst->pixels, byte_sz);

    /* Clip src rectangle against dst bounds without overflow */
    int64_t x0 = (int64_t)dst_x;
    int64_t y0 = (int64_t)dst_y;
    int64_t x1 = x0 + (int64_t)src->w;
    int64_t y1 = y0 + (int64_t)src->h;

    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > (int64_t)dst->w) x1 = (int64_t)dst->w;
    if (y1 > (int64_t)dst->h) y1 = (int64_t)dst->h;

    if (x0 < x1 && y0 < y1 && opacity > 0.0) {
        for (int64_t dy = y0; dy < y1; dy++) {
            int64_t sy = dy - (int64_t)dst_y;
            for (int64_t dx = x0; dx < x1; dx++) {
                int64_t sx = dx - (int64_t)dst_x;
                const uint8_t *sp = src->pixels + ((size_t)sy * (size_t)src->w + (size_t)sx) * 4u;
                uint8_t       *dp = out + ((size_t)dy * (size_t)dst->w + (size_t)dx) * 4u;

                double sa = ((double)sp[3] / 255.0) * opacity;
                if (sa <= 0.0) {
                    continue;
                }
                if (sa >= 1.0) {
                    dp[0] = sp[0];
                    dp[1] = sp[1];
                    dp[2] = sp[2];
                    dp[3] = 255;
                    continue;
                }
                double da = (double)dp[3] / 255.0;
                double inv_sa = 1.0 - sa;
                double out_a = sa + da * inv_sa;
                if (out_a <= 0.0) {
                    dp[0] = dp[1] = dp[2] = dp[3] = 0;
                } else {
                    for (int c = 0; c < 3; c++) {
                        double val = ((double)sp[c] * sa + (double)dp[c] * da * inv_sa) / out_a;
                        dp[c] = euimg_clamp_u8_double(val);
                    }
                    dp[3] = euimg_clamp_u8_double(out_a * 255.0);
                }
            }
        }
    }

    return euimg_commit_result(dst, dst->w, dst->h, out, in_place);
}

euimg_image_t *euimg_grayscale(euimg_image_t *img, int in_place) {
    if (img == NULL || img->pixels == NULL) {
        euimg_set_error_internal("euimg_grayscale: NULL image handle");
        return NULL;
    }
    size_t byte_sz = 0;
    if (!euimg_check_dims(img->w, img->h, &byte_sz)) {
        return NULL;
    }
    uint8_t *dst = (uint8_t *)malloc(byte_sz);
    if (dst == NULL) {
        euimg_set_error_internal("euimg_grayscale: out of memory");
        return NULL;
    }
    size_t npixels = (size_t)img->w * (size_t)img->h;
    for (size_t i = 0; i < npixels; i++) {
        size_t off = i * 4u;
        const uint8_t *sp = img->pixels + off;
        uint8_t y = euimg_clamp_u8_double(0.2126 * sp[0] + 0.7152 * sp[1] + 0.0722 * sp[2]);
        dst[off + 0] = y;
        dst[off + 1] = y;
        dst[off + 2] = y;
        dst[off + 3] = sp[3];
    }
    return euimg_commit_result(img, img->w, img->h, dst, in_place);
}

static void euimg_box_blur_h(const float *src, float *dst, int w, int h, int r) {
    double inv = 1.0 / (double)(2 * r + 1);
    for (int y = 0; y < h; y++) {
        const float *row = src + (size_t)y * (size_t)w * 4u;
        float       *out = dst + (size_t)y * (size_t)w * 4u;

        double acc[4] = {0.0, 0.0, 0.0, 0.0};
        for (int k = -r; k <= r; k++) {
            int cx = (k < 0) ? 0 : ((k >= w) ? (w - 1) : k);
            const float *p = row + (size_t)cx * 4u;
            acc[0] += p[0];
            acc[1] += p[1];
            acc[2] += p[2];
            acc[3] += p[3];
        }

        for (int x = 0; x < w; x++) {
            float *dp = out + (size_t)x * 4u;
            dp[0] = (float)(acc[0] * inv);
            dp[1] = (float)(acc[1] * inv);
            dp[2] = (float)(acc[2] * inv);
            dp[3] = (float)(acc[3] * inv);

            int add_x = x + r + 1;
            int sub_x = x - r;
            if (add_x >= w) add_x = w - 1;
            if (sub_x < 0)  sub_x = 0;

            const float *pa = row + (size_t)add_x * 4u;
            const float *ps = row + (size_t)sub_x * 4u;
            acc[0] += pa[0] - ps[0];
            acc[1] += pa[1] - ps[1];
            acc[2] += pa[2] - ps[2];
            acc[3] += pa[3] - ps[3];
        }
    }
}

static void euimg_box_blur_v(const float *src, float *dst, int w, int h, int r) {
    double inv = 1.0 / (double)(2 * r + 1);
    size_t stride = (size_t)w * 4u;
    for (int x = 0; x < w; x++) {
        double acc[4] = {0.0, 0.0, 0.0, 0.0};
        for (int k = -r; k <= r; k++) {
            int cy = (k < 0) ? 0 : ((k >= h) ? (h - 1) : k);
            const float *p = src + (size_t)cy * stride + (size_t)x * 4u;
            acc[0] += p[0];
            acc[1] += p[1];
            acc[2] += p[2];
            acc[3] += p[3];
        }

        for (int y = 0; y < h; y++) {
            float *dp = dst + (size_t)y * stride + (size_t)x * 4u;
            dp[0] = (float)(acc[0] * inv);
            dp[1] = (float)(acc[1] * inv);
            dp[2] = (float)(acc[2] * inv);
            dp[3] = (float)(acc[3] * inv);

            int add_y = y + r + 1;
            int sub_y = y - r;
            if (add_y >= h) add_y = h - 1;
            if (sub_y < 0)  sub_y = 0;

            const float *pa = src + (size_t)add_y * stride + (size_t)x * 4u;
            const float *ps = src + (size_t)sub_y * stride + (size_t)x * 4u;
            acc[0] += pa[0] - ps[0];
            acc[1] += pa[1] - ps[1];
            acc[2] += pa[2] - ps[2];
            acc[3] += pa[3] - ps[3];
        }
    }
}

euimg_image_t *euimg_blur(euimg_image_t *img, float radius, int in_place) {
    if (img == NULL || img->pixels == NULL) {
        euimg_set_error_internal("euimg_blur: NULL image handle");
        return NULL;
    }
    if (!isfinite(radius) || radius < 0.0f) {
        euimg_set_error_internal("euimg_blur: radius must be >= 0 and finite");
        return NULL;
    }
    if (radius < 0.5f) {
        if (in_place) {
            euimg_clear_error();
            return img;
        }
        return euimg_clone(img);
    }

    size_t byte_sz = 0;
    if (!euimg_check_dims(img->w, img->h, &byte_sz)) {
        return NULL;
    }
    size_t npixels = (size_t)img->w * (size_t)img->h;
    if (npixels > (SIZE_MAX / (4u * sizeof(float)))) {
        euimg_set_error_internal("euimg_blur: buffer size overflow");
        return NULL;
    }
    size_t fbytes = npixels * 4u * sizeof(float);

    float *buf_a = (float *)malloc(fbytes);
    float *buf_b = (float *)malloc(fbytes);
    uint8_t *dst = (uint8_t *)malloc(byte_sz);
    if (buf_a == NULL || buf_b == NULL || dst == NULL) {
        free(buf_a);
        free(buf_b);
        free(dst);
        euimg_set_error_internal("euimg_blur: out of memory");
        return NULL;
    }

    /* Premultiply alpha to avoid dark halos at transparent edges */
    for (size_t i = 0; i < npixels; i++) {
        size_t off = i * 4u;
        float a = (float)img->pixels[off + 3] / 255.0f;
        buf_a[off + 0] = (float)img->pixels[off + 0] * a;
        buf_a[off + 1] = (float)img->pixels[off + 1] * a;
        buf_a[off + 2] = (float)img->pixels[off + 2] * a;
        buf_a[off + 3] = (float)img->pixels[off + 3];
    }

    /* 3-pass box blur approximating Gaussian */
    int box_r = (int)lround((double)radius * 0.65);
    if (box_r < 1) box_r = 1;
    if (box_r > 256) box_r = 256;

    for (int pass = 0; pass < 3; pass++) {
        euimg_box_blur_h(buf_a, buf_b, img->w, img->h, box_r);
        euimg_box_blur_v(buf_b, buf_a, img->w, img->h, box_r);
    }

    /* Un-premultiply back to straight RGBA8 */
    for (size_t i = 0; i < npixels; i++) {
        size_t off = i * 4u;
        float af = buf_a[off + 3];
        if (af <= 0.5f) {
            dst[off + 0] = 0;
            dst[off + 1] = 0;
            dst[off + 2] = 0;
            dst[off + 3] = 0;
        } else {
            float inv_a = 255.0f / af;
            dst[off + 0] = euimg_clamp_u8_double((double)(buf_a[off + 0] * inv_a));
            dst[off + 1] = euimg_clamp_u8_double((double)(buf_a[off + 1] * inv_a));
            dst[off + 2] = euimg_clamp_u8_double((double)(buf_a[off + 2] * inv_a));
            dst[off + 3] = euimg_clamp_u8_double((double)af);
        }
    }

    free(buf_a);
    free(buf_b);
    return euimg_commit_result(img, img->w, img->h, dst, in_place);
}

euimg_image_t *euimg_brightness_contrast(euimg_image_t *img, float brightness,
                                         float contrast, int in_place) {
    if (img == NULL || img->pixels == NULL) {
        euimg_set_error_internal("euimg_brightness_contrast: NULL image handle");
        return NULL;
    }
    if (!isfinite(brightness) || brightness < -1.0f || brightness > 1.0f) {
        euimg_set_error_internal("brightness must be in range -1.0..1.0");
        return NULL;
    }
    if (!isfinite(contrast) || contrast < -1.0f) {
        euimg_set_error_internal("contrast must be >= -1.0");
        return NULL;
    }
    size_t byte_sz = 0;
    if (!euimg_check_dims(img->w, img->h, &byte_sz)) {
        return NULL;
    }
    uint8_t *dst = (uint8_t *)malloc(byte_sz);
    if (dst == NULL) {
        euimg_set_error_internal("euimg_brightness_contrast: out of memory");
        return NULL;
    }

    double factor = 1.0 + (double)contrast;
    double shift  = (double)brightness * 255.0;
    size_t npixels = (size_t)img->w * (size_t)img->h;
    for (size_t i = 0; i < npixels; i++) {
        size_t off = i * 4u;
        for (int c = 0; c < 3; c++) {
            double v = ((double)img->pixels[off + (size_t)c] - 128.0) * factor + 128.0 + shift;
            dst[off + (size_t)c] = euimg_clamp_u8_double(v);
        }
        dst[off + 3] = img->pixels[off + 3];
    }

    return euimg_commit_result(img, img->w, img->h, dst, in_place);
}

/* ---- Batch & zero-copy pixel access (0-based coordinates) ---- */

int euimg_get_pixel(const euimg_image_t *img, int x, int y,
                    uint8_t *r, uint8_t *g, uint8_t *b, uint8_t *a) {
    if (img == NULL || img->pixels == NULL) {
        euimg_set_error_internal("euimg_get_pixel: NULL image handle");
        return 0;
    }
    if (x < 0 || y < 0 || x >= img->w || y >= img->h) {
        euimg_set_error_internal("euimg_get_pixel: coordinates out of bounds");
        return 0;
    }
    const uint8_t *p = img->pixels + ((size_t)y * (size_t)img->w + (size_t)x) * 4u;
    if (r != NULL) *r = p[0];
    if (g != NULL) *g = p[1];
    if (b != NULL) *b = p[2];
    if (a != NULL) *a = p[3];
    euimg_clear_error();
    return 1;
}

int euimg_set_pixel(euimg_image_t *img, int x, int y,
                    uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    if (img == NULL || img->pixels == NULL) {
        euimg_set_error_internal("euimg_set_pixel: NULL image handle");
        return 0;
    }
    if (x < 0 || y < 0 || x >= img->w || y >= img->h) {
        euimg_set_error_internal("euimg_set_pixel: coordinates out of bounds");
        return 0;
    }
    uint8_t *p = img->pixels + ((size_t)y * (size_t)img->w + (size_t)x) * 4u;
    p[0] = r;
    p[1] = g;
    p[2] = b;
    p[3] = a;
    euimg_clear_error();
    return 1;
}

int euimg_get_row(const euimg_image_t *img, int y, uint8_t *out_rgba, size_t buf_bytes) {
    if (img == NULL || img->pixels == NULL || out_rgba == NULL) {
        euimg_set_error_internal("euimg_get_row: NULL argument");
        return 0;
    }
    if (y < 0 || y >= img->h) {
        euimg_set_error_internal("euimg_get_row: y out of bounds");
        return 0;
    }
    size_t row_bytes = (size_t)img->w * 4u;
    if (buf_bytes < row_bytes) {
        euimg_set_error_internal("euimg_get_row: buffer too small");
        return 0;
    }
    memcpy(out_rgba, img->pixels + (size_t)y * row_bytes, row_bytes);
    euimg_clear_error();
    return 1;
}

int euimg_set_row(euimg_image_t *img, int y, const uint8_t *in_rgba, size_t buf_bytes) {
    if (img == NULL || img->pixels == NULL || in_rgba == NULL) {
        euimg_set_error_internal("euimg_set_row: NULL argument");
        return 0;
    }
    if (y < 0 || y >= img->h) {
        euimg_set_error_internal("euimg_set_row: y out of bounds");
        return 0;
    }
    size_t row_bytes = (size_t)img->w * 4u;
    if (buf_bytes < row_bytes) {
        euimg_set_error_internal("euimg_set_row: buffer too small");
        return 0;
    }
    memcpy(img->pixels + (size_t)y * row_bytes, in_rgba, row_bytes);
    euimg_clear_error();
    return 1;
}

int euimg_get_region(const euimg_image_t *img, int x, int y, int w, int h,
                     uint8_t *out_rgba, size_t buf_bytes) {
    if (img == NULL || img->pixels == NULL || out_rgba == NULL) {
        euimg_set_error_internal("euimg_get_region: NULL argument");
        return 0;
    }
    if (x < 0 || y < 0 || w <= 0 || h <= 0 || x > img->w - w || y > img->h - h) {
        euimg_set_error_internal("euimg_get_region: region out of bounds");
        return 0;
    }
    if ((size_t)w > (SIZE_MAX / 4u) / (size_t)h) {
        euimg_set_error_internal("euimg_get_region: size overflow");
        return 0;
    }
    size_t need = (size_t)w * (size_t)h * 4u;
    if (buf_bytes < need) {
        euimg_set_error_internal("euimg_get_region: buffer too small");
        return 0;
    }
    size_t row_bytes = (size_t)w * 4u;
    for (int row = 0; row < h; row++) {
        const uint8_t *sp = img->pixels + ((size_t)(y + row) * (size_t)img->w + (size_t)x) * 4u;
        memcpy(out_rgba + (size_t)row * row_bytes, sp, row_bytes);
    }
    euimg_clear_error();
    return 1;
}

int euimg_set_region(euimg_image_t *img, int x, int y, int w, int h,
                     const uint8_t *in_rgba, size_t buf_bytes) {
    if (img == NULL || img->pixels == NULL || in_rgba == NULL) {
        euimg_set_error_internal("euimg_set_region: NULL argument");
        return 0;
    }
    if (x < 0 || y < 0 || w <= 0 || h <= 0 || x > img->w - w || y > img->h - h) {
        euimg_set_error_internal("euimg_set_region: region out of bounds");
        return 0;
    }
    if ((size_t)w > (SIZE_MAX / 4u) / (size_t)h) {
        euimg_set_error_internal("euimg_set_region: size overflow");
        return 0;
    }
    size_t need = (size_t)w * (size_t)h * 4u;
    if (buf_bytes < need) {
        euimg_set_error_internal("euimg_set_region: buffer too small");
        return 0;
    }
    size_t row_bytes = (size_t)w * 4u;
    for (int row = 0; row < h; row++) {
        uint8_t *dp = img->pixels + ((size_t)(y + row) * (size_t)img->w + (size_t)x) * 4u;
        memcpy(dp, in_rgba + (size_t)row * row_bytes, row_bytes);
    }
    euimg_clear_error();
    return 1;
}

int euimg_to_bytes(const euimg_image_t *img, uint8_t *out_rgba, size_t buf_bytes) {
    if (img == NULL || img->pixels == NULL || out_rgba == NULL) {
        euimg_set_error_internal("euimg_to_bytes: NULL argument");
        return 0;
    }
    size_t need = euimg_byte_size(img);
    if (need == 0 || buf_bytes < need) {
        euimg_set_error_internal("euimg_to_bytes: buffer too small");
        return 0;
    }
    memcpy(out_rgba, img->pixels, need);
    euimg_clear_error();
    return 1;
}

int euimg_from_bytes(euimg_image_t *img, const uint8_t *in_rgba, size_t buf_bytes) {
    if (img == NULL || img->pixels == NULL || in_rgba == NULL) {
        euimg_set_error_internal("euimg_from_bytes: NULL argument");
        return 0;
    }
    size_t need = euimg_byte_size(img);
    if (need == 0 || buf_bytes < need) {
        euimg_set_error_internal("euimg_from_bytes: buffer too small");
        return 0;
    }
    memcpy(img->pixels, in_rgba, need);
    euimg_clear_error();
    return 1;
}

uint8_t *euimg_data_ptr(euimg_image_t *img) {
    return (img != NULL) ? img->pixels : NULL;
}

size_t euimg_byte_size(const euimg_image_t *img) {
    if (img == NULL || img->w <= 0 || img->h <= 0) {
        return 0;
    }
    if ((size_t)img->w > (SIZE_MAX / 4u) / (size_t)img->h) {
        return 0;
    }
    return (size_t)img->w * (size_t)img->h * 4u;
}

int euimg_fill_rect(euimg_image_t *img, int x, int y, int w, int h,
                    uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    if (img == NULL || img->pixels == NULL) {
        euimg_set_error_internal("euimg_fill_rect: NULL image handle");
        return 0;
    }
    if (x < 0 || y < 0 || w <= 0 || h <= 0 || x > img->w - w || y > img->h - h) {
        euimg_set_error_internal("euimg_fill_rect: rectangle out of bounds");
        return 0;
    }
    for (int row = 0; row < h; row++) {
        uint8_t *dp = img->pixels + ((size_t)(y + row) * (size_t)img->w + (size_t)x) * 4u;
        for (int col = 0; col < w; col++) {
            size_t off = (size_t)col * 4u;
            dp[off + 0] = r;
            dp[off + 1] = g;
            dp[off + 2] = b;
            dp[off + 3] = a;
        }
    }
    euimg_clear_error();
    return 1;
}
