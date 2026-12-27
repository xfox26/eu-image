#ifndef EUIMAGE_INTERNAL_H
#define EUIMAGE_INTERNAL_H

#include "euimage.h"

#include <stdio.h>

#if !defined(_WIN32) && (defined(__GNUC__) || defined(__clang__))
#  define EUIMG_HIDDEN __attribute__((visibility("hidden")))
#else
#  define EUIMG_HIDDEN
#endif

/* Internal error helpers (defined in euimage.c) */
EUIMG_HIDDEN void euimg_set_error_internal(const char *msg);

/* Internal file helpers (defined in euimage.c) */
EUIMG_HIDDEN FILE *euimg_fopen_utf8(const char *path, const char *mode);
EUIMG_HIDDEN int euimg_read_file_bytes(const char *path, uint8_t **out_buf, size_t *out_len);

/* Internal EXIF orientation extraction (defined in euimage_exif.c); returns 1..8 (1 on none/invalid). */
EUIMG_HIDDEN int euimg_exif_get_orientation_mem(const uint8_t *data, size_t len);

#endif /* EUIMAGE_INTERNAL_H */
