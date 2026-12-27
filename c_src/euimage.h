#ifndef EUIMAGE_H
#define EUIMAGE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#if defined(_WIN32) || defined(__CYGWIN__)
#  if defined(EUIMAGE_EXPORTS)
#    define EUIMG_API __declspec(dllexport)
#  else
#    define EUIMG_API __declspec(dllimport)
#  endif
#elif defined(__GNUC__) || defined(__clang__)
#  define EUIMG_API __attribute__((visibility("default")))
#else
#  define EUIMG_API
#endif

/* Image output formats */
enum {
    EUIMG_FMT_PNG           = 1,
    EUIMG_FMT_JPEG          = 2,
    EUIMG_FMT_WEBP          = 3,
    EUIMG_FMT_WEBP_LOSSLESS = 4,
    EUIMG_FMT_BMP           = 5,
    EUIMG_FMT_TGA           = 6
};

/* HDR tone mapping operators */
enum {
    EUIMG_TONEMAP_ACES     = 1,
    EUIMG_TONEMAP_REINHARD = 2
};

/* Default decompression bomb protection limits */
#define EUIMG_DEFAULT_MAX_WIDTH  16384
#define EUIMG_DEFAULT_MAX_HEIGHT 16384

/* Opaque image handle */
typedef struct euimg_image euimg_image_t;

/* ---- Diagnostics & global configuration ---- */

/* Returns the eu-image library version string (e.g. "0.1.0"). */
EUIMG_API const char *euimg_version(void);

/* Returns the last error message on the calling thread ("" if none). */
EUIMG_API const char *euimg_last_error(void);

/* Clears the calling thread's last error message. */
EUIMG_API void euimg_clear_error(void);

/*
 * Configures the maximum allowed image dimensions for decoding/creation
 * (decompression bomb protection). Thread-safe (atomic).
 * Returns 1 on success, 0 if max_w <= 0 or max_h <= 0.
 */
EUIMG_API int euimg_set_max_dimensions(int max_w, int max_h);

/* Retrieves the current maximum allowed image dimensions. Thread-safe. */
EUIMG_API void euimg_get_max_dimensions(int *out_w, int *out_h);

#ifdef __cplusplus
}
#endif

#endif /* EUIMAGE_H */
