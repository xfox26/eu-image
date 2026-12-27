#include "euimage.h"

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
#define EUIMAGE_VERSION_STR "0.1.0-dev"
#endif

#define EUIMG_ERRMSG_CAP 512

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

static void euimg_set_error(const char *msg) {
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
static FILE *euimg_fopen_utf8(const char *path, const char *mode) {
    if (path == NULL || mode == NULL) {
        return NULL;
    }
    int wpath_len = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, NULL, 0);
    if (wpath_len <= 0) {
        /* Fallback for legacy ANSI paths if not valid UTF-8 */
        wpath_len = MultiByteToWideChar(CP_ACP, 0, path, -1, NULL, 0);
        if (wpath_len <= 0) {
            return NULL;
        }
        wchar_t *wpath = (wchar_t *)malloc((size_t)wpath_len * sizeof(wchar_t));
        if (wpath == NULL) {
            return NULL;
        }
        MultiByteToWideChar(CP_ACP, 0, path, -1, wpath, wpath_len);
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
    wchar_t *wpath = (wchar_t *)malloc((size_t)wpath_len * sizeof(wchar_t));
    if (wpath == NULL) {
        return NULL;
    }
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, wpath, wpath_len);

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
static FILE *euimg_fopen_utf8(const char *path, const char *mode) {
    if (path == NULL || mode == NULL) {
        return NULL;
    }
    return fopen(path, mode);
}
#endif

/* Atomic decompression bomb limits (default 16384 x 16384, [RISK-073]) */
static atomic_int g_max_width  = EUIMG_DEFAULT_MAX_WIDTH;
static atomic_int g_max_height = EUIMG_DEFAULT_MAX_HEIGHT;

const char *euimg_version(void) {
    /* Reference libwebp decoder & encoder entry points so static libwebp links cleanly. */
    (void)WebPGetDecoderVersion();
    (void)WebPGetEncoderVersion();
    (void)euimg_fopen_utf8;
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
        euimg_set_error("max dimensions must be positive");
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
