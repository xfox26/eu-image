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
    EUIMG_FMT_AUTO          = 0,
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

/* EXIF entry value types */
enum {
    EUIMG_EXIF_INT    = 1,
    EUIMG_EXIF_DOUBLE = 2,
    EUIMG_EXIF_STRING = 3
};

/* Default decompression bomb protection limits */
#define EUIMG_DEFAULT_MAX_WIDTH  16384
#define EUIMG_DEFAULT_MAX_HEIGHT 16384

/* Opaque handles */
typedef struct euimg_image euimg_image_t;
typedef struct euimg_exif  euimg_exif_t;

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

/* ---- Lifecycle, loading, probing & saving ---- */

/* Creates a new w x h RGBA8 image filled with (r, g, b, a). Returns NULL on error. */
EUIMG_API euimg_image_t *euimg_create(int w, int h, uint8_t r, uint8_t g, uint8_t b, uint8_t a);

/* Creates an independent deep copy of img. Returns NULL on error. */
EUIMG_API euimg_image_t *euimg_clone(const euimg_image_t *img);

/*
 * Loads an image from a UTF-8 file path (PNG, JPEG, WebP, BMP, TGA, GIF).
 * If auto_orient != 0, applies EXIF orientation (1..8) automatically.
 * Returns NULL on error.
 */
EUIMG_API euimg_image_t *euimg_load(const char *path, int auto_orient);

/* Loads an image from an in-memory buffer. Returns NULL on error. */
EUIMG_API euimg_image_t *euimg_load_mem(const uint8_t *data, size_t len, int auto_orient);

/*
 * Loads a Radiance HDR (.hdr) image from path with positive linear exposure
 * multiplier and tonemap_op (EUIMG_TONEMAP_ACES or EUIMG_TONEMAP_REINHARD).
 * Returns NULL on error.
 */
EUIMG_API euimg_image_t *euimg_load_hdr(const char *path, float exposure, int tonemap_op);

/* Loads a Radiance HDR (.hdr) image from memory. Returns NULL on error. */
EUIMG_API euimg_image_t *euimg_load_hdr_mem(const uint8_t *data, size_t len, float exposure, int tonemap_op);

/*
 * Probes image dimensions/channels/HDR status from file without decoding pixels.
 * Returns 1 on success, 0 on error.
 */
EUIMG_API int euimg_probe(const char *path, int *out_w, int *out_h, int *out_channels, int *out_is_hdr);

/* Probes image dimensions/channels/HDR status from memory. Returns 1 on success, 0 on error. */
EUIMG_API int euimg_probe_mem(const uint8_t *data, size_t len, int *out_w, int *out_h, int *out_channels, int *out_is_hdr);

/* Frees an image handle (NULL-safe). */
EUIMG_API void euimg_free(euimg_image_t *img);

/* Returns image width in pixels (0 if img is NULL). */
EUIMG_API int euimg_width(const euimg_image_t *img);

/* Returns image height in pixels (0 if img is NULL). */
EUIMG_API int euimg_height(const euimg_image_t *img);

/*
 * Saves img to path using fmt (EUIMG_FMT_AUTO infers from extension) and
 * quality (1..100, or 0 for format default). Strips EXIF/GPS metadata.
 * Returns 1 on success, 0 on error.
 */
EUIMG_API int euimg_save(const euimg_image_t *img, const char *path, int fmt, int quality);

/*
 * Encodes img into a newly allocated memory buffer (*out_data, *out_len).
 * fmt must be a concrete EUIMG_FMT_* (not AUTO). Caller must free *out_data
 * with euimg_free_mem(). Strips EXIF/GPS metadata.
 * Returns 1 on success, 0 on error.
 */
EUIMG_API int euimg_save_mem(const euimg_image_t *img, int fmt, int quality, uint8_t **out_data, size_t *out_len);

/* Frees a buffer allocated by euimg_save_mem() (NULL-safe). */
EUIMG_API void euimg_free_mem(void *ptr);

/* ---- Geometry & filters (in_place = 1 mutates img; 0 returns new handle) ---- */

EUIMG_API euimg_image_t *euimg_crop(euimg_image_t *img, int x, int y, int w, int h, int in_place);
EUIMG_API euimg_image_t *euimg_resize(euimg_image_t *img, int new_w, int new_h, int in_place);
EUIMG_API euimg_image_t *euimg_thumbnail(euimg_image_t *img, int max_w, int max_h, int in_place);
EUIMG_API euimg_image_t *euimg_fit_cover(euimg_image_t *img, int target_w, int target_h, int in_place);
EUIMG_API euimg_image_t *euimg_rotate_90(euimg_image_t *img, int in_place);
EUIMG_API euimg_image_t *euimg_rotate_180(euimg_image_t *img, int in_place);
EUIMG_API euimg_image_t *euimg_rotate_270(euimg_image_t *img, int in_place);
EUIMG_API euimg_image_t *euimg_rotate(euimg_image_t *img, double angle_deg, uint8_t bg_r, uint8_t bg_g, uint8_t bg_b, uint8_t bg_a, int in_place);
EUIMG_API euimg_image_t *euimg_flip_h(euimg_image_t *img, int in_place);
EUIMG_API euimg_image_t *euimg_flip_v(euimg_image_t *img, int in_place);
EUIMG_API euimg_image_t *euimg_paste(euimg_image_t *dst, const euimg_image_t *src, int dst_x, int dst_y, double opacity, int in_place);
EUIMG_API euimg_image_t *euimg_grayscale(euimg_image_t *img, int in_place);
EUIMG_API euimg_image_t *euimg_blur(euimg_image_t *img, float radius, int in_place);
EUIMG_API euimg_image_t *euimg_brightness_contrast(euimg_image_t *img, float brightness, float contrast, int in_place);

/* ---- Batch & zero-copy pixel access (0-based coordinates) ---- */

EUIMG_API int euimg_get_pixel(const euimg_image_t *img, int x, int y, uint8_t *r, uint8_t *g, uint8_t *b, uint8_t *a);
EUIMG_API int euimg_set_pixel(euimg_image_t *img, int x, int y, uint8_t r, uint8_t g, uint8_t b, uint8_t a);
EUIMG_API int euimg_get_row(const euimg_image_t *img, int y, uint8_t *out_rgba, size_t buf_bytes);
EUIMG_API int euimg_set_row(euimg_image_t *img, int y, const uint8_t *in_rgba, size_t buf_bytes);
EUIMG_API int euimg_get_region(const euimg_image_t *img, int x, int y, int w, int h, uint8_t *out_rgba, size_t buf_bytes);
EUIMG_API int euimg_set_region(euimg_image_t *img, int x, int y, int w, int h, const uint8_t *in_rgba, size_t buf_bytes);
EUIMG_API int euimg_to_bytes(const euimg_image_t *img, uint8_t *out_rgba, size_t buf_bytes);
EUIMG_API int euimg_from_bytes(euimg_image_t *img, const uint8_t *in_rgba, size_t buf_bytes);
EUIMG_API uint8_t *euimg_data_ptr(euimg_image_t *img);
EUIMG_API size_t euimg_byte_size(const euimg_image_t *img);
EUIMG_API int euimg_fill_rect(euimg_image_t *img, int x, int y, int w, int h, uint8_t r, uint8_t g, uint8_t b, uint8_t a);

/* ---- Read-only EXIF metadata (JPEG APP1 & WebP RIFF EXIF) ---- */

/* Parses EXIF metadata from file. Returns empty handle (count 0) if no EXIF; NULL on I/O error. */
EUIMG_API euimg_exif_t *euimg_exif_file(const char *path);

/* Parses EXIF metadata from memory. Returns empty handle (count 0) if no EXIF; NULL on invalid input. */
EUIMG_API euimg_exif_t *euimg_exif_mem(const uint8_t *data, size_t len);

/* Frees an EXIF handle (NULL-safe). */
EUIMG_API void euimg_exif_free(euimg_exif_t *exif);

/* Returns the number of parsed EXIF entries (0 if none or NULL). */
EUIMG_API int euimg_exif_count(const euimg_exif_t *exif);

/* Returns the key name at index (0..count-1), or "" if out of range. */
EUIMG_API const char *euimg_exif_key(const euimg_exif_t *exif, int index);

/* Returns the entry type (EUIMG_EXIF_INT / DOUBLE / STRING), or 0 if out of range. */
EUIMG_API int euimg_exif_type(const euimg_exif_t *exif, int index);

/* Returns the integer value at index (or 0 if out of range / wrong type). */
EUIMG_API int euimg_exif_int(const euimg_exif_t *exif, int index);

/* Returns the floating-point value at index (or 0.0 if out of range / wrong type). */
EUIMG_API double euimg_exif_double(const euimg_exif_t *exif, int index);

/* Returns the string value at index (or "" if out of range / wrong type). */
EUIMG_API const char *euimg_exif_string(const euimg_exif_t *exif, int index);

#ifdef __cplusplus
}
#endif

#endif /* EUIMAGE_H */
