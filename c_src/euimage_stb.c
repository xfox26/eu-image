/*
 * euimage_stb.c — Single translation unit for vendored stb implementations.
 *
 * Compiled with hidden symbol visibility so zero stbi_* / stbir_* symbols
 * are exported from libeuimage.so / euimage.dll (see [RISK-072]).
 */

#if !defined(_WIN32) && (defined(__GNUC__) || defined(__clang__))
#  define EUIMG_STB_HIDDEN __attribute__((visibility("hidden")))
#else
#  define EUIMG_STB_HIDDEN
#endif

#define STBIDEF  EUIMG_STB_HIDDEN
#define STBIWDEF EUIMG_STB_HIDDEN
#define STBIRDEF EUIMG_STB_HIDDEN

/* Unused legacy formats disabled per project rules; never flip vertically on load. */
#define STBI_NO_PSD
#define STBI_NO_PIC
#define STBI_NO_PNM

#ifdef _WIN32
/* Avoid MinGW posix emutls pulling in libwinpthread-1.dll (see [EINS-013] / [RISK-070]). */
#  define STBI_NO_THREAD_LOCALS
#  define STBI_NO_FAILURE_STRINGS
#endif

#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

#define STB_IMAGE_RESIZE_IMPLEMENTATION
#include "stb_image_resize2.h"
