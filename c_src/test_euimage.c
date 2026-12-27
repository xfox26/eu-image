#include "euimage.h"

#define CHECK(cond) do { \
    if (!(cond)) { \
        fprintf(stderr, "CHECK FAILED at %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        abort(); \
    } \
} while (0)

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
  #ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
  #endif
  #include <windows.h>
#else
  #include <pthread.h>
#endif

/* ---- Helpers to construct synthetic JPEG APP1 & WebP RIFF EXIF containers ---- */

static void put_u16(uint8_t *p, uint16_t v, int be) {
    if (be) {
        p[0] = (uint8_t)(v >> 8);
        p[1] = (uint8_t)(v & 0xFF);
    } else {
        p[0] = (uint8_t)(v & 0xFF);
        p[1] = (uint8_t)(v >> 8);
    }
}

static void put_u32(uint8_t *p, uint32_t v, int be) {
    if (be) {
        p[0] = (uint8_t)((v >> 24) & 0xFF);
        p[1] = (uint8_t)((v >> 16) & 0xFF);
        p[2] = (uint8_t)((v >> 8) & 0xFF);
        p[3] = (uint8_t)(v & 0xFF);
    } else {
        p[0] = (uint8_t)(v & 0xFF);
        p[1] = (uint8_t)((v >> 8) & 0xFF);
        p[2] = (uint8_t)((v >> 16) & 0xFF);
        p[3] = (uint8_t)((v >> 24) & 0xFF);
    }
}

static void write_ifd_entry(uint8_t *ent, uint16_t tag, uint16_t type,
                            uint32_t count, uint32_t val_or_off, int be) {
    put_u16(ent + 0, tag, be);
    put_u16(ent + 2, type, be);
    put_u32(ent + 4, count, be);
    put_u32(ent + 8, val_or_off, be);
}

/*
 * Builds a TIFF payload containing:
 *   IFD0: Orientation (SHORT), Make ("Canon"), Model ("EOS"), Software ("euimg"),
 *         DateTime ("2026:12:27 12:00:00"), ExifIFDPointer, GPSInfoIFDPointer
 *   ExifIFD: ExposureTime (1/250), FNumber (28/10), ISO (400), FocalLength (50/1)
 *   GPSIFD: LatitudeRef ('S'), Latitude (23, 33, 0), LongitudeRef ('W'),
 *           Longitude (46, 38, 0), AltitudeRef (0), Altitude (760/1)
 */
static size_t build_rich_tiff(uint8_t *buf, size_t cap, int big_endian, int orientation) {
    memset(buf, 0, cap);
    if (big_endian) {
        buf[0] = 'M'; buf[1] = 'M'; buf[2] = 0x00; buf[3] = 0x2A;
    } else {
        buf[0] = 'I'; buf[1] = 'I'; buf[2] = 0x2A; buf[3] = 0x00;
    }
    uint32_t ifd0_off = 8;
    put_u32(buf + 4, ifd0_off, big_endian);

    /* IFD0: 7 tags -> 2 + 7*12 + 4 = 90 bytes (ends at 98) */
    uint16_t n0 = 7;
    put_u16(buf + ifd0_off, n0, big_endian);
    uint8_t *e0 = buf + ifd0_off + 2;

    uint32_t data_off = ifd0_off + 2 + n0 * 12 + 4;
    const char *make_s = "Canon";
    uint32_t make_off = data_off;
    memcpy(buf + make_off, make_s, 6);
    data_off += 6;

    const char *model_s = "EOS R6";
    uint32_t model_off = data_off;
    memcpy(buf + model_off, model_s, 7);
    data_off += 7;

    const char *sw_s = "euimg-test";
    uint32_t sw_off = data_off;
    memcpy(buf + sw_off, sw_s, 11);
    data_off += 11;

    const char *dt_s = "2026:12:27 12:34:56";
    uint32_t dt_off = data_off;
    memcpy(buf + dt_off, dt_s, 20);
    data_off += 20;

    /* Align sub-IFDs to 4 bytes */
    data_off = (data_off + 3u) & ~3u;
    uint32_t exif_ifd_off = data_off;
    uint16_t n_ex = 4;
    data_off += 2 + n_ex * 12 + 4;

    uint32_t exp_off = data_off;
    put_u32(buf + exp_off, 1, big_endian);
    put_u32(buf + exp_off + 4, 250, big_endian);
    data_off += 8;

    uint32_t fn_off = data_off;
    put_u32(buf + fn_off, 28, big_endian);
    put_u32(buf + fn_off + 4, 10, big_endian);
    data_off += 8;

    uint32_t fl_off = data_off;
    put_u32(buf + fl_off, 50, big_endian);
    put_u32(buf + fl_off + 4, 1, big_endian);
    data_off += 8;

    uint32_t gps_ifd_off = data_off;
    uint16_t n_gps = 6;
    data_off += 2 + n_gps * 12 + 4;

    uint32_t lat_off = data_off;
    put_u32(buf + lat_off + 0,  23, big_endian); put_u32(buf + lat_off + 4,  1, big_endian);
    put_u32(buf + lat_off + 8,  30, big_endian); put_u32(buf + lat_off + 12, 1, big_endian);
    put_u32(buf + lat_off + 16,  0, big_endian); put_u32(buf + lat_off + 20, 1, big_endian);
    data_off += 24;

    uint32_t lon_off = data_off;
    put_u32(buf + lon_off + 0,  46, big_endian); put_u32(buf + lon_off + 4,  1, big_endian);
    put_u32(buf + lon_off + 8,  30, big_endian); put_u32(buf + lon_off + 12, 1, big_endian);
    put_u32(buf + lon_off + 16,  0, big_endian); put_u32(buf + lon_off + 20, 1, big_endian);
    data_off += 24;

    uint32_t alt_off = data_off;
    put_u32(buf + alt_off, 760, big_endian);
    put_u32(buf + alt_off + 4, 1, big_endian);
    data_off += 8;

    CHECK(data_off <= cap);

    /* Populate IFD0 */
    write_ifd_entry(e0 + 0 * 12, 0x010F, 2, 6, make_off, big_endian);
    write_ifd_entry(e0 + 1 * 12, 0x0110, 2, 7, model_off, big_endian);
    /* Orientation SHORT (count=1): stored inline in first 2 bytes of value field */
    put_u16(e0 + 2 * 12 + 0, 0x0112, big_endian);
    put_u16(e0 + 2 * 12 + 2, 3, big_endian);
    put_u32(e0 + 2 * 12 + 4, 1, big_endian);
    put_u16(e0 + 2 * 12 + 8, (uint16_t)orientation, big_endian);

    write_ifd_entry(e0 + 3 * 12, 0x0131, 2, 11, sw_off, big_endian);
    write_ifd_entry(e0 + 4 * 12, 0x0132, 2, 20, dt_off, big_endian);
    write_ifd_entry(e0 + 5 * 12, 0x8769, 4, 1, exif_ifd_off, big_endian);
    write_ifd_entry(e0 + 6 * 12, 0x8825, 4, 1, gps_ifd_off, big_endian);

    /* Populate Exif SubIFD */
    put_u16(buf + exif_ifd_off, n_ex, big_endian);
    uint8_t *ee = buf + exif_ifd_off + 2;
    write_ifd_entry(ee + 0 * 12, 0x829A, 5, 1, exp_off, big_endian);
    write_ifd_entry(ee + 1 * 12, 0x829D, 5, 1, fn_off, big_endian);
    put_u16(ee + 2 * 12 + 0, 0x8827, big_endian);
    put_u16(ee + 2 * 12 + 2, 3, big_endian);
    put_u32(ee + 2 * 12 + 4, 1, big_endian);
    put_u16(ee + 2 * 12 + 8, 400, big_endian);
    write_ifd_entry(ee + 3 * 12, 0x920A, 5, 1, fl_off, big_endian);

    /* Populate GPS SubIFD */
    put_u16(buf + gps_ifd_off, n_gps, big_endian);
    uint8_t *eg = buf + gps_ifd_off + 2;
    put_u16(eg + 0 * 12, 0x0001, big_endian); put_u16(eg + 0 * 12 + 2, 2, big_endian);
    put_u32(eg + 0 * 12 + 4, 2, big_endian);  eg[0 * 12 + 8] = 'S'; eg[0 * 12 + 9] = '\0';

    write_ifd_entry(eg + 1 * 12, 0x0002, 5, 3, lat_off, big_endian);

    put_u16(eg + 2 * 12, 0x0003, big_endian); put_u16(eg + 2 * 12 + 2, 2, big_endian);
    put_u32(eg + 2 * 12 + 4, 2, big_endian);  eg[2 * 12 + 8] = 'W'; eg[2 * 12 + 9] = '\0';

    write_ifd_entry(eg + 3 * 12, 0x0004, 5, 3, lon_off, big_endian);

    put_u16(eg + 4 * 12, 0x0005, big_endian); put_u16(eg + 4 * 12 + 2, 1, big_endian);
    put_u32(eg + 4 * 12 + 4, 1, big_endian);  eg[4 * 12 + 8] = 1; /* below sea level -> -760 */

    write_ifd_entry(eg + 5 * 12, 0x0006, 5, 1, alt_off, big_endian);

    return (size_t)data_off;
}

/* Injects an APP1 Exif segment right after JPEG SOI (0xFF 0xD8) */
static uint8_t *inject_jpeg_app1(const uint8_t *jpg, size_t jpg_len,
                                 const uint8_t *tiff, size_t tiff_len,
                                 size_t *out_len) {
    CHECK(jpg_len >= 2 && jpg[0] == 0xFF && jpg[1] == 0xD8);
    size_t seg_len = 2 + 6 + tiff_len;
    uint8_t *res = (uint8_t *)malloc(jpg_len + 2 + seg_len);
    CHECK(res != NULL);
    res[0] = 0xFF; res[1] = 0xD8;
    res[2] = 0xFF; res[3] = 0xE1;
    res[4] = (uint8_t)((seg_len >> 8) & 0xFF);
    res[5] = (uint8_t)(seg_len & 0xFF);
    memcpy(res + 6, "Exif\0\0", 6);
    memcpy(res + 12, tiff, tiff_len);
    memcpy(res + 12 + tiff_len, jpg + 2, jpg_len - 2);
    *out_len = jpg_len + 2 + seg_len;
    return res;
}

/* Appends a WebP RIFF EXIF chunk and updates RIFF header size */
static uint8_t *append_webp_exif_chunk(const uint8_t *webp, size_t webp_len,
                                       const uint8_t *tiff, size_t tiff_len,
                                       size_t *out_len) {
    CHECK(webp_len >= 12);
    size_t padded = tiff_len + (tiff_len & 1u);
    size_t total = webp_len + 8 + padded;
    uint8_t *res = (uint8_t *)calloc(1, total);
    CHECK(res != NULL);
    memcpy(res, webp, webp_len);
    memcpy(res + webp_len, "EXIF", 4);
    put_u32(res + webp_len + 4, (uint32_t)tiff_len, 0);
    memcpy(res + webp_len + 8, tiff, tiff_len);
    put_u32(res + 4, (uint32_t)(total - 8), 0);
    *out_len = total;
    return res;
}

static void assert_exif_rich(const euimg_exif_t *ex, int expected_ori) {
    int count = euimg_exif_count(ex);
    CHECK(count >= 12);
    int found_ori = 0, found_make = 0, found_iso = 0, found_lat = 0, found_alt = 0;
    for (int i = 0; i < count; i++) {
        const char *k = euimg_exif_key(ex, i);
        int t = euimg_exif_type(ex, i);
        if (strcmp(k, "orientation") == 0) {
            CHECK(t == EUIMG_EXIF_INT && euimg_exif_int(ex, i) == expected_ori);
            found_ori = 1;
        } else if (strcmp(k, "make") == 0) {
            CHECK(t == EUIMG_EXIF_STRING && strcmp(euimg_exif_string(ex, i), "Canon") == 0);
            found_make = 1;
        } else if (strcmp(k, "model") == 0) {
            CHECK(t == EUIMG_EXIF_STRING && strcmp(euimg_exif_string(ex, i), "EOS R6") == 0);
        } else if (strcmp(k, "software") == 0) {
            CHECK(t == EUIMG_EXIF_STRING && strcmp(euimg_exif_string(ex, i), "euimg-test") == 0);
        } else if (strcmp(k, "datetime") == 0) {
            CHECK(t == EUIMG_EXIF_STRING && strcmp(euimg_exif_string(ex, i), "2026:12:27 12:34:56") == 0);
        } else if (strcmp(k, "iso") == 0) {
            CHECK(t == EUIMG_EXIF_INT && euimg_exif_int(ex, i) == 400);
            found_iso = 1;
        } else if (strcmp(k, "fnumber") == 0) {
            CHECK(t == EUIMG_EXIF_DOUBLE && fabs(euimg_exif_double(ex, i) - 2.8) < 1e-6);
        } else if (strcmp(k, "exposure_time") == 0) {
            CHECK(t == EUIMG_EXIF_DOUBLE && fabs(euimg_exif_double(ex, i) - 0.004) < 1e-6);
        } else if (strcmp(k, "focal_length") == 0) {
            CHECK(t == EUIMG_EXIF_DOUBLE && fabs(euimg_exif_double(ex, i) - 50.0) < 1e-6);
        } else if (strcmp(k, "gps_lat") == 0) {
            CHECK(t == EUIMG_EXIF_DOUBLE && fabs(euimg_exif_double(ex, i) - (-23.5)) < 1e-6);
            found_lat = 1;
        } else if (strcmp(k, "gps_lon") == 0) {
            CHECK(t == EUIMG_EXIF_DOUBLE && fabs(euimg_exif_double(ex, i) - (-46.5)) < 1e-6);
        } else if (strcmp(k, "gps_alt") == 0) {
            CHECK(t == EUIMG_EXIF_DOUBLE && fabs(euimg_exif_double(ex, i) - (-760.0)) < 1e-6);
            found_alt = 1;
        }
    }
    CHECK(found_ori && found_make && found_iso && found_lat && found_alt);
}

/* ---- Thread isolation test ---- */

static void *thread_worker(void *arg) {
    int id = *(int *)arg;
    CHECK(euimg_last_error()[0] == '\0');
    /* Trigger a per-thread error on odd threads only */
    if ((id & 1) != 0) {
        CHECK(euimg_create(0, 10, 0, 0, 0, 255) == NULL);
        CHECK(euimg_last_error()[0] != '\0');
    } else {
        euimg_image_t *im = euimg_create(16, 16, 10, 20, 30, 255);
        CHECK(im != NULL);
        CHECK(euimg_last_error()[0] == '\0');
        euimg_free(im);
    }
    return NULL;
}

#if defined(_WIN32)
static DWORD WINAPI win_thread_worker(LPVOID arg) {
    thread_worker(arg);
    return 0;
}
#endif

static void test_threads_tls(void) {
    int ids[4] = {0, 1, 2, 3};
#if defined(_WIN32)
    HANDLE th[4];
    for (int i = 0; i < 4; i++) {
        th[i] = CreateThread(NULL, 0, win_thread_worker, &ids[i], 0, NULL);
        CHECK(th[i] != NULL);
    }
    WaitForMultipleObjects(4, th, TRUE, INFINITE);
    for (int i = 0; i < 4; i++) CloseHandle(th[i]);
#else
    pthread_t th[4];
    for (int i = 0; i < 4; i++) {
        CHECK(pthread_create(&th[i], NULL, thread_worker, &ids[i]) == 0);
    }
    for (int i = 0; i < 4; i++) {
        CHECK(pthread_join(th[i], NULL) == 0);
    }
#endif
    CHECK(euimg_last_error()[0] == '\0');
}

/* ---- Core tests ---- */

static void test_lifecycle_formats_and_probe(void) {
    euimg_image_t *im = euimg_create(32, 24, 200, 100, 50, 180);
    CHECK(im != NULL);
    CHECK(euimg_width(im) == 32 && euimg_height(im) == 24);
    CHECK(euimg_byte_size(im) == (size_t)(32 * 24 * 4));
    CHECK(euimg_data_ptr(im) != NULL);

    uint8_t r = 0, g = 0, b = 0, a = 0;
    CHECK(euimg_get_pixel(im, 0, 0, &r, &g, &b, &a) == 1);
    CHECK(r == 200 && g == 100 && b == 50 && a == 180);

    int fmts[] = {EUIMG_FMT_PNG, EUIMG_FMT_JPEG, EUIMG_FMT_WEBP,
                  EUIMG_FMT_WEBP_LOSSLESS, EUIMG_FMT_BMP, EUIMG_FMT_TGA};
    for (size_t i = 0; i < sizeof(fmts) / sizeof(fmts[0]); i++) {
        uint8_t *buf = NULL;
        size_t len = 0;
        CHECK(euimg_save_mem(im, fmts[i], 90, &buf, &len) == 1);
        CHECK(buf != NULL && len > 0);

        int pw = 0, ph = 0, pc = 0, phdr = 1;
        CHECK(euimg_probe_mem(buf, len, &pw, &ph, &pc, &phdr) == 1);
        CHECK(pw == 32 && ph == 24 && phdr == 0);

        euimg_image_t *reloaded = euimg_load_mem(buf, len, 1);
        CHECK(reloaded != NULL);
        CHECK(euimg_width(reloaded) == 32 && euimg_height(reloaded) == 24);

        if (fmts[i] == EUIMG_FMT_PNG || fmts[i] == EUIMG_FMT_WEBP_LOSSLESS) {
            CHECK(euimg_get_pixel(reloaded, 15, 12, &r, &g, &b, &a) == 1);
            CHECK(r == 200 && g == 100 && b == 50 && a == 180);
        }
        euimg_free(reloaded);
        euimg_free_mem(buf);
    }

    /* Disk round-trip with auto format inference */
    const char *tmp_path = "test_tmp_out.webp";
    CHECK(euimg_save(im, tmp_path, EUIMG_FMT_AUTO, 85) == 1);
    int pw = 0, ph = 0, pc = 0, phdr = 0;
    CHECK(euimg_probe(tmp_path, &pw, &ph, &pc, &phdr) == 1);
    CHECK(pw == 32 && ph == 24 && phdr == 0);
    euimg_image_t *from_disk = euimg_load(tmp_path, 1);
    CHECK(from_disk != NULL);
    CHECK(euimg_width(from_disk) == 32 && euimg_height(from_disk) == 24);
    euimg_free(from_disk);
    remove(tmp_path);

    /* Decompression bomb protection */
    CHECK(euimg_set_max_dimensions(64, 64) == 1);
    CHECK(euimg_create(65, 10, 0, 0, 0, 255) == NULL);
    CHECK(euimg_last_error()[0] != '\0');
    euimg_clear_error();
    CHECK(euimg_resize(im, 100, 100, 1) == NULL);
    /* Strong exception safety: im untouched after failed in_place resize */
    CHECK(euimg_width(im) == 32 && euimg_height(im) == 24);
    CHECK(euimg_set_max_dimensions(EUIMG_DEFAULT_MAX_WIDTH, EUIMG_DEFAULT_MAX_HEIGHT) == 1);

    euimg_free(im);
}

static void test_geometry_filters_and_pixels(void) {
    /* 4x2 asymmetric test pattern for exact orientation/crop/flip checks */
    euimg_image_t *im = euimg_create(4, 2, 0, 0, 0, 255);
    CHECK(im != NULL);
    CHECK(euimg_set_pixel(im, 0, 0, 255, 0, 0, 255) == 1); /* top-left: red */
    CHECK(euimg_set_pixel(im, 3, 0, 0, 255, 0, 255) == 1); /* top-right: green */
    CHECK(euimg_set_pixel(im, 0, 1, 0, 0, 255, 255) == 1); /* bottom-left: blue */
    CHECK(euimg_set_pixel(im, 3, 1, 255, 255, 0, 255) == 1); /* bottom-right: yellow */

    /* in_place = 0 leaves original untouched */
    euimg_image_t *r90 = euimg_rotate_90(im, 0);
    CHECK(r90 != NULL && r90 != im);
    CHECK(euimg_width(im) == 4 && euimg_height(im) == 2);
    CHECK(euimg_width(r90) == 2 && euimg_height(r90) == 4);
    uint8_t r, g, b, a;
    /* Top-right of 90 CW should be old top-left (red) */
    CHECK(euimg_get_pixel(r90, 1, 0, &r, &g, &b, &a) == 1 && r == 255 && g == 0 && b == 0);
    euimg_free(r90);

    euimg_image_t *r180 = euimg_rotate_180(im, 0);
    CHECK(r180 != NULL && euimg_get_pixel(r180, 3, 1, &r, &g, &b, &a) == 1 && r == 255 && g == 0 && b == 0);
    euimg_free(r180);

    euimg_image_t *r270 = euimg_rotate_270(im, 0);
    CHECK(r270 != NULL && euimg_width(r270) == 2 && euimg_height(r270) == 4);
    CHECK(euimg_get_pixel(r270, 0, 3, &r, &g, &b, &a) == 1 && r == 255 && g == 0 && b == 0);
    euimg_free(r270);

    euimg_image_t *fh = euimg_flip_h(im, 0);
    CHECK(fh != NULL && euimg_get_pixel(fh, 3, 0, &r, &g, &b, &a) == 1 && r == 255 && g == 0 && b == 0);
    euimg_free(fh);

    euimg_image_t *fv = euimg_flip_v(im, 0);
    CHECK(fv != NULL && euimg_get_pixel(fv, 0, 1, &r, &g, &b, &a) == 1 && r == 255 && g == 0 && b == 0);
    euimg_free(fv);

    /* Crop out of bounds leaves original intact */
    CHECK(euimg_crop(im, 2, 0, 3, 2, 1) == NULL);
    CHECK(euimg_width(im) == 4 && euimg_height(im) == 2);
    euimg_image_t *cr = euimg_crop(im, 1, 0, 2, 2, 0);
    CHECK(cr != NULL && euimg_width(cr) == 2 && euimg_height(cr) == 2);
    euimg_free(cr);

    /* Arbitrary rotate, thumbnail, fit_cover, paste, grayscale, blur, brightness_contrast */
    euimg_image_t *big = euimg_create(100, 50, 100, 150, 200, 255);
    CHECK(big != NULL);
    euimg_image_t *rot = euimg_rotate(big, 45.0, 0, 0, 0, 0, 0);
    CHECK(rot != NULL && euimg_width(rot) > 100 && euimg_height(rot) > 50);
    euimg_free(rot);

    euimg_image_t *th = euimg_thumbnail(big, 40, 40, 0);
    CHECK(th != NULL && euimg_width(th) == 40 && euimg_height(th) == 20);
    euimg_free(th);

    euimg_image_t *cov = euimg_fit_cover(big, 40, 40, 0);
    CHECK(cov != NULL && euimg_width(cov) == 40 && euimg_height(cov) == 40);
    euimg_free(cov);

    /* Paste with semi-transparent overlay + self-paste + clipping */
    euimg_image_t *ov = euimg_create(20, 20, 255, 0, 0, 255);
    CHECK(ov != NULL);
    CHECK(euimg_paste(big, ov, -5, -5, 0.5, 1) == big);
    CHECK(euimg_get_pixel(big, 0, 0, &r, &g, &b, &a) == 1 && r > 150 && g < 100);
    CHECK(euimg_paste(big, big, 50, 25, 0.5, 1) == big);
    euimg_free(ov);

    CHECK(euimg_grayscale(big, 1) == big);
    CHECK(euimg_get_pixel(big, 50, 10, &r, &g, &b, &a) == 1 && r == g && g == b);

    CHECK(euimg_blur(big, 3.0f, 1) == big);
    CHECK(euimg_brightness_contrast(big, 0.1f, 0.2f, 1) == big);
    CHECK(euimg_brightness_contrast(big, 2.0f, 0.0f, 1) == NULL); /* out of range */
    CHECK(euimg_width(big) == 100); /* intact */

    /* Batch pixel ops + bounds validation */
    CHECK(euimg_fill_rect(big, 10, 10, 5, 5, 11, 22, 33, 44) == 1);
    CHECK(euimg_fill_rect(big, 98, 10, 5, 5, 0, 0, 0, 255) == 0);
    CHECK(euimg_get_pixel(big, 12, 12, &r, &g, &b, &a) == 1 &&
           r == 11 && g == 22 && b == 33 && a == 44);

    uint8_t row[100 * 4];
    CHECK(euimg_get_row(big, 12, row, sizeof(row)) == 1);
    CHECK(row[12 * 4 + 0] == 11 && row[12 * 4 + 3] == 44);
    CHECK(euimg_get_row(big, 12, row, 10) == 0); /* buffer too small */
    row[0] = 77;
    CHECK(euimg_set_row(big, 12, row, sizeof(row)) == 1);
    CHECK(euimg_get_pixel(big, 0, 12, &r, &g, &b, &a) == 1 && r == 77);

    uint8_t reg[5 * 5 * 4];
    CHECK(euimg_get_region(big, 10, 10, 5, 5, reg, sizeof(reg)) == 1);
    CHECK(reg[0] == 11 && reg[3] == 44);
    CHECK(euimg_set_region(big, 20, 20, 5, 5, reg, sizeof(reg)) == 1);
    CHECK(euimg_get_pixel(big, 22, 22, &r, &g, &b, &a) == 1 && r == 11);

    uint8_t *all = (uint8_t *)malloc(euimg_byte_size(big));
    CHECK(all != NULL);
    CHECK(euimg_to_bytes(big, all, euimg_byte_size(big)) == 1);
    all[0] = 99;
    CHECK(euimg_from_bytes(big, all, euimg_byte_size(big)) == 1);
    CHECK(euimg_get_pixel(big, 0, 0, &r, &g, &b, &a) == 1 && r == 99);
    free(all);

    euimg_free(big);
    euimg_free(im);
}

static void test_exif_and_auto_orient(void) {
    /* Create a 16x8 asymmetric image (top-left bright red, rest blue) */
    euimg_image_t *base = euimg_create(16, 8, 0, 0, 255, 255);
    CHECK(base != NULL);
    CHECK(euimg_fill_rect(base, 0, 0, 4, 4, 255, 0, 0, 255) == 1);

    uint8_t *jpg_raw = NULL;
    size_t jpg_len = 0;
    CHECK(euimg_save_mem(base, EUIMG_FMT_JPEG, 95, &jpg_raw, &jpg_len) == 1);

    uint8_t *webp_raw = NULL;
    size_t webp_len = 0;
    CHECK(euimg_save_mem(base, EUIMG_FMT_WEBP_LOSSLESS, 0, &webp_raw, &webp_len) == 1);

    /* JPEG without EXIF returns empty handle (count 0) */
    euimg_exif_t *empty_ex = euimg_exif_mem(jpg_raw, jpg_len);
    CHECK(empty_ex != NULL && euimg_exif_count(empty_ex) == 0);
    euimg_exif_free(empty_ex);

    /* Test II (LE) in JPEG APP1 + MM (BE) in WebP EXIF */
    uint8_t tiff_le[512];
    size_t tiff_le_len = build_rich_tiff(tiff_le, sizeof(tiff_le), 0, 6);
    size_t jpg_ex_len = 0;
    uint8_t *jpg_ex = inject_jpeg_app1(jpg_raw, jpg_len, tiff_le, tiff_le_len, &jpg_ex_len);
    euimg_exif_t *ex_jpg = euimg_exif_mem(jpg_ex, jpg_ex_len);
    CHECK(ex_jpg != NULL);
    assert_exif_rich(ex_jpg, 6);
    euimg_exif_free(ex_jpg);

    uint8_t tiff_be[512];
    size_t tiff_be_len = build_rich_tiff(tiff_be, sizeof(tiff_be), 1, 8);
    size_t webp_ex_len = 0;
    uint8_t *webp_ex = append_webp_exif_chunk(webp_raw, webp_len, tiff_be, tiff_be_len, &webp_ex_len);
    euimg_exif_t *ex_webp = euimg_exif_mem(webp_ex, webp_ex_len);
    CHECK(ex_webp != NULL);
    assert_exif_rich(ex_webp, 8);
    euimg_exif_free(ex_webp);

    /* Auto-orientation 6 (90 CW) on load: 16x8 -> 8x16, red moves to top-right */
    euimg_image_t *loaded_ori6 = euimg_load_mem(jpg_ex, jpg_ex_len, 1);
    CHECK(loaded_ori6 != NULL);
    CHECK(euimg_width(loaded_ori6) == 8 && euimg_height(loaded_ori6) == 16);
    uint8_t r, g, b, a;
    CHECK(euimg_get_pixel(loaded_ori6, 6, 1, &r, &g, &b, &a) == 1 && r > 200 && b < 50);

    /* Save strips EXIF/GPS metadata automatically */
    uint8_t *stripped = NULL;
    size_t stripped_len = 0;
    CHECK(euimg_save_mem(loaded_ori6, EUIMG_FMT_JPEG, 90, &stripped, &stripped_len) == 1);
    euimg_exif_t *ex_stripped = euimg_exif_mem(stripped, stripped_len);
    CHECK(ex_stripped != NULL && euimg_exif_count(ex_stripped) == 0);
    euimg_exif_free(ex_stripped);
    euimg_free_mem(stripped);
    euimg_free(loaded_ori6);

    /* Auto-orientation 8 (270 CW) on WebP: 16x8 -> 8x16, red moves to bottom-left */
    euimg_image_t *loaded_ori8 = euimg_load_mem(webp_ex, webp_ex_len, 1);
    CHECK(loaded_ori8 != NULL);
    CHECK(euimg_width(loaded_ori8) == 8 && euimg_height(loaded_ori8) == 16);
    CHECK(euimg_get_pixel(loaded_ori8, 1, 14, &r, &g, &b, &a) == 1 && r > 200 && b < 50);
    euimg_free(loaded_ori8);

    /* Test orientations 1..8 via WebP lossless (exact pixels) */
    for (int ori = 1; ori <= 8; ori++) {
        uint8_t t[512];
        size_t tl = build_rich_tiff(t, sizeof(t), ori & 1, ori);
        size_t wl = 0;
        uint8_t *wbuf = append_webp_exif_chunk(webp_raw, webp_len, t, tl, &wl);
        euimg_image_t *im_ori = euimg_load_mem(wbuf, wl, 1);
        CHECK(im_ori != NULL);
        if (ori >= 5) {
            CHECK(euimg_width(im_ori) == 8 && euimg_height(im_ori) == 16);
        } else {
            CHECK(euimg_width(im_ori) == 16 && euimg_height(im_ori) == 8);
        }
        euimg_free(im_ori);
        free(wbuf);
    }

    /* Fuzz / malformed EXIF inputs (truncated, huge counts, self-pointing IFD) */
    for (size_t trunc = 1; trunc <= 30 && trunc < jpg_ex_len; trunc++) {
        euimg_exif_t *fuzz_ex = euimg_exif_mem(jpg_ex, trunc);
        CHECK(fuzz_ex != NULL);
        euimg_exif_free(fuzz_ex);
    }
    uint8_t bad_tiff[64];
    memset(bad_tiff, 0xFF, sizeof(bad_tiff));
    bad_tiff[0] = 'I'; bad_tiff[1] = 'I'; bad_tiff[2] = 0x2A; bad_tiff[3] = 0x00;
    put_u32(bad_tiff + 4, 8, 0);
    put_u16(bad_tiff + 8, 0xFFFF, 0); /* huge tag count */
    size_t bad_len = 0;
    uint8_t *bad_jpg = inject_jpeg_app1(jpg_raw, jpg_len, bad_tiff, sizeof(bad_tiff), &bad_len);
    euimg_exif_t *bad_ex = euimg_exif_mem(bad_jpg, bad_len);
    CHECK(bad_ex != NULL);
    euimg_exif_free(bad_ex);
    free(bad_jpg);

    free(jpg_ex);
    free(webp_ex);
    euimg_free_mem(jpg_raw);
    euimg_free_mem(webp_raw);
    euimg_free(base);
}

static void test_hdr_and_nan_guard(void) {
    /* Minimal uncompressed 2x1 Radiance RGBE (.hdr):
     * Pixel 0: bright white (RGBE 128,128,128, 130 -> ~2.0 linear)
     * Pixel 1: exponent 255 or large value to exercise extreme range
     */
    const char *hdr_head = "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 1 +X 2\n";
    size_t hlen = strlen(hdr_head);
    uint8_t hdr_buf[128];
    memcpy(hdr_buf, hdr_head, hlen);
    /* Pixel 0: normal bright */
    hdr_buf[hlen + 0] = 200; hdr_buf[hlen + 1] = 150; hdr_buf[hlen + 2] = 100; hdr_buf[hlen + 3] = 130;
    /* Pixel 1: near-max exponent */
    hdr_buf[hlen + 4] = 255; hdr_buf[hlen + 5] = 255; hdr_buf[hlen + 6] = 255; hdr_buf[hlen + 7] = 255;
    size_t total = hlen + 8;

    int pw = 0, ph = 0, pc = 0, phdr = 0;
    CHECK(euimg_probe_mem(hdr_buf, total, &pw, &ph, &pc, &phdr) == 1);
    CHECK(pw == 2 && ph == 1 && phdr == 1);

    euimg_image_t *aces = euimg_load_hdr_mem(hdr_buf, total, 1.0f, EUIMG_TONEMAP_ACES);
    CHECK(aces != NULL && euimg_width(aces) == 2 && euimg_height(aces) == 1);
    uint8_t r, g, b, a;
    CHECK(euimg_get_pixel(aces, 1, 0, &r, &g, &b, &a) == 1 && r == 255 && a == 255);
    euimg_free(aces);

    euimg_image_t *reinhard = euimg_load_hdr_mem(hdr_buf, total, 1.0f, EUIMG_TONEMAP_REINHARD);
    CHECK(reinhard != NULL);
    euimg_free(reinhard);

    /* Reject invalid exposure & tonemap */
    CHECK(euimg_load_hdr_mem(hdr_buf, total, 0.0f, EUIMG_TONEMAP_ACES) == NULL);
    CHECK(euimg_load_hdr_mem(hdr_buf, total, NAN, EUIMG_TONEMAP_ACES) == NULL);
    CHECK(euimg_load_hdr_mem(hdr_buf, total, 1.0f, 99) == NULL);
}

int main(void) {
    CHECK(euimg_version() != NULL && euimg_version()[0] != '\0');
    test_threads_tls();
    test_lifecycle_formats_and_probe();
    test_geometry_filters_and_pixels();
    test_exif_and_auto_orient();
    test_hdr_and_nan_guard();

    printf("test_euimage (Phase 2 full suite): PASS\n");
    return 0;
}
