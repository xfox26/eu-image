/*
 * euimage_exif.c — Pure-C99 read-only EXIF parser (MIT License, zero deps).
 *
 * Supports JPEG APP1 ("Exif\0\0") and WebP RIFF ("EXIF" chunk) containers,
 * TIFF little-endian ("II") and big-endian ("MM") IFDs, with strict overflow
 * and bounds checking on every offset, count, and IFD pointer (see [RISK-073]).
 */

#include "euimage_internal.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define EUIMG_EXIF_MAX_ENTRIES   32
#define EUIMG_EXIF_MAX_IFD_TAGS  512
#define EUIMG_EXIF_STR_MAX       256

typedef struct {
    char   key[32];
    int    type;
    int    ival;
    double dval;
    char   sval[EUIMG_EXIF_STR_MAX];
} euimg_exif_entry_t;

struct euimg_exif {
    euimg_exif_entry_t entries[EUIMG_EXIF_MAX_ENTRIES];
    int count;
};

/* ---- Safe overflow-free buffer readers ---- */

static int exif_range_ok(size_t offset, size_t need, size_t total) {
    return offset <= total && need <= total - offset;
}

static uint16_t exif_u16(const uint8_t *p, int big_endian) {
    if (big_endian) {
        return (uint16_t)(((uint16_t)p[0] << 8) | (uint16_t)p[1]);
    }
    return (uint16_t)(((uint16_t)p[1] << 8) | (uint16_t)p[0]);
}

static uint32_t exif_u32(const uint8_t *p, int big_endian) {
    if (big_endian) {
        return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
               ((uint32_t)p[2] << 8)  | (uint32_t)p[3];
    }
    return ((uint32_t)p[3] << 24) | ((uint32_t)p[2] << 16) |
           ((uint32_t)p[1] << 8)  | (uint32_t)p[0];
}

static uint32_t exif_u32_le(const uint8_t *p) {
    return ((uint32_t)p[3] << 24) | ((uint32_t)p[2] << 16) |
           ((uint32_t)p[1] << 8)  | (uint32_t)p[0];
}

static uint16_t exif_u16_be(const uint8_t *p) {
    return (uint16_t)(((uint16_t)p[0] << 8) | (uint16_t)p[1]);
}

/* ---- Entry insertion / deduplication ---- */

static euimg_exif_entry_t *exif_find_or_alloc(euimg_exif_t *ex, const char *key) {
    for (int i = 0; i < ex->count; i++) {
        if (strcmp(ex->entries[i].key, key) == 0) {
            return &ex->entries[i];
        }
    }
    if (ex->count >= EUIMG_EXIF_MAX_ENTRIES) {
        return NULL;
    }
    euimg_exif_entry_t *e = &ex->entries[ex->count++];
    memset(e, 0, sizeof(*e));
    snprintf(e->key, sizeof(e->key), "%s", key);
    return e;
}

static void exif_put_int(euimg_exif_t *ex, const char *key, int val) {
    euimg_exif_entry_t *e = exif_find_or_alloc(ex, key);
    if (e != NULL) {
        e->type = EUIMG_EXIF_INT;
        e->ival = val;
    }
}

static void exif_put_double(euimg_exif_t *ex, const char *key, double val) {
    if (!isfinite(val)) {
        return;
    }
    euimg_exif_entry_t *e = exif_find_or_alloc(ex, key);
    if (e != NULL) {
        e->type = EUIMG_EXIF_DOUBLE;
        e->dval = val;
    }
}

static void exif_put_string(euimg_exif_t *ex, const char *key, const char *str) {
    if (str == NULL || str[0] == '\0') {
        return;
    }
    euimg_exif_entry_t *e = exif_find_or_alloc(ex, key);
    if (e != NULL) {
        e->type = EUIMG_EXIF_STRING;
        snprintf(e->sval, sizeof(e->sval), "%s", str);
    }
}

/* ---- TIFF type reading helpers ---- */

static size_t exif_type_size(uint16_t t) {
    switch (t) {
        case 1:  /* BYTE */
        case 2:  /* ASCII */
        case 6:  /* SBYTE */
        case 7:  /* UNDEFINED */
            return 1;
        case 3:  /* SHORT */
        case 8:  /* SSHORT */
            return 2;
        case 4:  /* LONG */
        case 9:  /* SLONG */
        case 11: /* FLOAT */
            return 4;
        case 5:  /* RATIONAL */
        case 10: /* SRATIONAL */
        case 12: /* DOUBLE */
            return 8;
        default:
            return 0;
    }
}

static int exif_tag_value_offset(const uint8_t *tiff, size_t tiff_len,
                                 const uint8_t *entry, int big_endian,
                                 uint16_t *out_type, uint32_t *out_count,
                                 const uint8_t **out_ptr, size_t *out_bytes) {
    uint16_t type = exif_u16(entry + 2, big_endian);
    uint32_t count = exif_u32(entry + 4, big_endian);
    size_t elem_sz = exif_type_size(type);
    if (elem_sz == 0 || count == 0) {
        return 0;
    }
    if ((size_t)count > (SIZE_MAX / elem_sz)) {
        return 0;
    }
    size_t total_bytes = (size_t)count * elem_sz;
    if (total_bytes <= 4) {
        *out_type = type;
        *out_count = count;
        *out_ptr = entry + 8;
        *out_bytes = total_bytes;
        return 1;
    }
    uint32_t val_off = exif_u32(entry + 8, big_endian);
    if (!exif_range_ok((size_t)val_off, total_bytes, tiff_len)) {
        return 0;
    }
    *out_type = type;
    *out_count = count;
    *out_ptr = tiff + val_off;
    *out_bytes = total_bytes;
    return 1;
}

static int exif_read_int_val(const uint8_t *ptr, uint16_t type, int big_endian, int *out_val) {
    if (type == 3) { /* SHORT */
        *out_val = (int)exif_u16(ptr, big_endian);
        return 1;
    }
    if (type == 4) { /* LONG */
        uint32_t v = exif_u32(ptr, big_endian);
        if (v > 0x7FFFFFFFu) {
            return 0;
        }
        *out_val = (int)v;
        return 1;
    }
    if (type == 1) { /* BYTE */
        *out_val = (int)ptr[0];
        return 1;
    }
    return 0;
}

static int exif_read_rational(const uint8_t *ptr, uint16_t type, int big_endian, double *out_val) {
    if (type == 5) { /* unsigned RATIONAL */
        uint32_t num = exif_u32(ptr, big_endian);
        uint32_t den = exif_u32(ptr + 4, big_endian);
        if (den == 0) {
            return 0;
        }
        *out_val = (double)num / (double)den;
        return 1;
    }
    if (type == 10) { /* signed SRATIONAL */
        int32_t num = (int32_t)exif_u32(ptr, big_endian);
        int32_t den = (int32_t)exif_u32(ptr + 4, big_endian);
        if (den == 0) {
            return 0;
        }
        *out_val = (double)num / (double)den;
        return 1;
    }
    return 0;
}

static void exif_read_ascii_trimmed(const uint8_t *ptr, size_t nbytes, char *out, size_t cap) {
    if (cap == 0) {
        return;
    }
    size_t len = 0;
    while (len < nbytes && ptr[len] != '\0') {
        len++;
    }
    while (len > 0 && (ptr[len - 1] == ' ' || ptr[len - 1] == '\t' ||
                       ptr[len - 1] == '\r' || ptr[len - 1] == '\n')) {
        len--;
    }
    if (len >= cap) {
        len = cap - 1;
    }
    memcpy(out, ptr, len);
    out[len] = '\0';
}

/* ---- IFD Parsers ---- */

static void exif_parse_gps_ifd(euimg_exif_t *ex, const uint8_t *tiff, size_t tiff_len,
                               size_t ifd_off, int big_endian) {
    if (!exif_range_ok(ifd_off, 2, tiff_len)) {
        return;
    }
    uint16_t ntags = exif_u16(tiff + ifd_off, big_endian);
    if (ntags > EUIMG_EXIF_MAX_IFD_TAGS) {
        ntags = EUIMG_EXIF_MAX_IFD_TAGS;
    }
    size_t table_bytes = (size_t)ntags * 12;
    if (!exif_range_ok(ifd_off + 2, table_bytes, tiff_len)) {
        return;
    }

    char lat_ref = 'N';
    char lon_ref = 'E';
    int  alt_ref = 0;
    int  has_lat = 0;
    int  has_lon = 0;
    int  has_alt = 0;
    double lat_deg = 0.0;
    double lon_deg = 0.0;
    double alt_m   = 0.0;

    for (uint16_t i = 0; i < ntags; i++) {
        const uint8_t *ent = tiff + ifd_off + 2 + (size_t)i * 12;
        uint16_t tag = exif_u16(ent, big_endian);
        uint16_t type = 0;
        uint32_t count = 0;
        const uint8_t *val = NULL;
        size_t bytes = 0;
        if (!exif_tag_value_offset(tiff, tiff_len, ent, big_endian, &type, &count, &val, &bytes)) {
            continue;
        }
        if (tag == 0x0001 && type == 2 && bytes >= 1) {
            if (val[0] == 'S' || val[0] == 's') {
                lat_ref = 'S';
            }
        } else if (tag == 0x0003 && type == 2 && bytes >= 1) {
            if (val[0] == 'W' || val[0] == 'w') {
                lon_ref = 'W';
            }
        } else if (tag == 0x0005 && type == 1 && bytes >= 1) {
            alt_ref = (val[0] == 1) ? 1 : 0;
        } else if ((tag == 0x0002 || tag == 0x0004) && (type == 5 || type == 10) && count == 3 && bytes == 24) {
            double d = 0.0, m = 0.0, s = 0.0;
            if (exif_read_rational(val,      type, big_endian, &d) &&
                exif_read_rational(val + 8,  type, big_endian, &m) &&
                exif_read_rational(val + 16, type, big_endian, &s)) {
                double deg = d + (m / 60.0) + (s / 3600.0);
                if (isfinite(deg)) {
                    if (tag == 0x0002) {
                        lat_deg = deg;
                        has_lat = 1;
                    } else {
                        lon_deg = deg;
                        has_lon = 1;
                    }
                }
            }
        } else if (tag == 0x0006 && (type == 5 || type == 10) && count >= 1 && bytes >= 8) {
            double a = 0.0;
            if (exif_read_rational(val, type, big_endian, &a) && isfinite(a)) {
                alt_m = a;
                has_alt = 1;
            }
        }
    }

    if (has_lat) {
        if (lat_ref == 'S') {
            lat_deg = -lat_deg;
        }
        exif_put_double(ex, "gps_lat", lat_deg);
    }
    if (has_lon) {
        if (lon_ref == 'W') {
            lon_deg = -lon_deg;
        }
        exif_put_double(ex, "gps_lon", lon_deg);
    }
    if (has_alt) {
        if (alt_ref == 1) {
            alt_m = -alt_m;
        }
        exif_put_double(ex, "gps_alt", alt_m);
    }
}

static void exif_parse_subifd(euimg_exif_t *ex, const uint8_t *tiff, size_t tiff_len,
                              size_t ifd_off, int big_endian) {
    if (!exif_range_ok(ifd_off, 2, tiff_len)) {
        return;
    }
    uint16_t ntags = exif_u16(tiff + ifd_off, big_endian);
    if (ntags > EUIMG_EXIF_MAX_IFD_TAGS) {
        ntags = EUIMG_EXIF_MAX_IFD_TAGS;
    }
    size_t table_bytes = (size_t)ntags * 12;
    if (!exif_range_ok(ifd_off + 2, table_bytes, tiff_len)) {
        return;
    }

    for (uint16_t i = 0; i < ntags; i++) {
        const uint8_t *ent = tiff + ifd_off + 2 + (size_t)i * 12;
        uint16_t tag = exif_u16(ent, big_endian);
        uint16_t type = 0;
        uint32_t count = 0;
        const uint8_t *val = NULL;
        size_t bytes = 0;
        if (!exif_tag_value_offset(tiff, tiff_len, ent, big_endian, &type, &count, &val, &bytes)) {
            continue;
        }

        if (tag == 0x829A && (type == 5 || type == 10) && bytes >= 8) {
            double v = 0.0;
            if (exif_read_rational(val, type, big_endian, &v)) {
                exif_put_double(ex, "exposure_time", v);
            }
        } else if (tag == 0x829D && (type == 5 || type == 10) && bytes >= 8) {
            double v = 0.0;
            if (exif_read_rational(val, type, big_endian, &v)) {
                exif_put_double(ex, "fnumber", v);
            }
        } else if (tag == 0x8827) {
            int iso = 0;
            if (exif_read_int_val(val, type, big_endian, &iso) && iso > 0) {
                exif_put_int(ex, "iso", iso);
            }
        } else if (tag == 0x920A && (type == 5 || type == 10) && bytes >= 8) {
            double v = 0.0;
            if (exif_read_rational(val, type, big_endian, &v)) {
                exif_put_double(ex, "focal_length", v);
            }
        } else if (tag == 0x9003 && type == 2) {
            char buf[EUIMG_EXIF_STR_MAX];
            exif_read_ascii_trimmed(val, bytes, buf, sizeof(buf));
            exif_put_string(ex, "datetime", buf);
        }
    }
}

static void exif_parse_tiff(euimg_exif_t *ex, const uint8_t *tiff, size_t tiff_len) {
    if (tiff_len < 8) {
        return;
    }
    int big_endian = -1;
    if (tiff[0] == 'I' && tiff[1] == 'I' && tiff[2] == 0x2A && tiff[3] == 0x00) {
        big_endian = 0;
    } else if (tiff[0] == 'M' && tiff[1] == 'M' && tiff[2] == 0x00 && tiff[3] == 0x2A) {
        big_endian = 1;
    } else {
        return;
    }

    uint32_t ifd0_off = exif_u32(tiff + 4, big_endian);
    if (!exif_range_ok((size_t)ifd0_off, 2, tiff_len)) {
        return;
    }

    uint16_t ntags = exif_u16(tiff + ifd0_off, big_endian);
    if (ntags > EUIMG_EXIF_MAX_IFD_TAGS) {
        ntags = EUIMG_EXIF_MAX_IFD_TAGS;
    }
    size_t table_bytes = (size_t)ntags * 12;
    if (!exif_range_ok((size_t)ifd0_off + 2, table_bytes, tiff_len)) {
        return;
    }

    uint32_t exif_sub_off = 0;
    uint32_t gps_sub_off  = 0;
    int      has_exif_sub = 0;
    int      has_gps_sub  = 0;

    for (uint16_t i = 0; i < ntags; i++) {
        const uint8_t *ent = tiff + ifd0_off + 2 + (size_t)i * 12;
        uint16_t tag = exif_u16(ent, big_endian);
        uint16_t type = 0;
        uint32_t count = 0;
        const uint8_t *val = NULL;
        size_t bytes = 0;
        if (!exif_tag_value_offset(tiff, tiff_len, ent, big_endian, &type, &count, &val, &bytes)) {
            continue;
        }

        if (tag == 0x0112) {
            int ori = 0;
            if (exif_read_int_val(val, type, big_endian, &ori) && ori >= 1 && ori <= 8) {
                exif_put_int(ex, "orientation", ori);
            }
        } else if (tag == 0x010F && type == 2) {
            char buf[EUIMG_EXIF_STR_MAX];
            exif_read_ascii_trimmed(val, bytes, buf, sizeof(buf));
            exif_put_string(ex, "make", buf);
        } else if (tag == 0x0110 && type == 2) {
            char buf[EUIMG_EXIF_STR_MAX];
            exif_read_ascii_trimmed(val, bytes, buf, sizeof(buf));
            exif_put_string(ex, "model", buf);
        } else if (tag == 0x0131 && type == 2) {
            char buf[EUIMG_EXIF_STR_MAX];
            exif_read_ascii_trimmed(val, bytes, buf, sizeof(buf));
            exif_put_string(ex, "software", buf);
        } else if (tag == 0x0132 && type == 2) {
            char buf[EUIMG_EXIF_STR_MAX];
            exif_read_ascii_trimmed(val, bytes, buf, sizeof(buf));
            exif_put_string(ex, "datetime", buf);
        } else if (tag == 0x8769 && type == 4 && bytes >= 4) {
            exif_sub_off = exif_u32(val, big_endian);
            has_exif_sub = 1;
        } else if (tag == 0x8825 && type == 4 && bytes >= 4) {
            gps_sub_off = exif_u32(val, big_endian);
            has_gps_sub = 1;
        }
    }

    if (has_exif_sub && exif_sub_off != ifd0_off) {
        exif_parse_subifd(ex, tiff, tiff_len, (size_t)exif_sub_off, big_endian);
    }
    if (has_gps_sub && gps_sub_off != ifd0_off && (!has_exif_sub || gps_sub_off != exif_sub_off)) {
        exif_parse_gps_ifd(ex, tiff, tiff_len, (size_t)gps_sub_off, big_endian);
    }
}

/* ---- Container extraction (JPEG APP1 & WebP RIFF EXIF) ---- */

static int exif_locate_tiff_in_jpeg(const uint8_t *data, size_t len,
                                    const uint8_t **out_tiff, size_t *out_len) {
    if (len < 4 || data[0] != 0xFF || data[1] != 0xD8) {
        return 0;
    }
    size_t pos = 2;
    while (pos < len) {
        if (data[pos] != 0xFF) {
            pos++;
            continue;
        }
        while (pos < len && data[pos] == 0xFF) {
            pos++;
        }
        if (pos >= len) {
            break;
        }
        uint8_t marker = data[pos++];
        if (marker == 0x00 || marker == 0x01 || (marker >= 0xD0 && marker <= 0xD8)) {
            continue;
        }
        if (marker == 0xD9 || marker == 0xDA) { /* EOI or SOS */
            break;
        }
        if (!exif_range_ok(pos, 2, len)) {
            break;
        }
        uint16_t seg_len = exif_u16_be(data + pos);
        if (seg_len < 2 || !exif_range_ok(pos, (size_t)seg_len, len)) {
            break;
        }
        if (marker == 0xE1 && seg_len >= 8) {
            const uint8_t *payload = data + pos + 2;
            size_t payload_len = (size_t)seg_len - 2;
            if (memcmp(payload, "Exif\0\0", 6) == 0) {
                *out_tiff = payload + 6;
                *out_len  = payload_len - 6;
                return 1;
            }
        }
        pos += (size_t)seg_len;
    }
    return 0;
}

static int exif_locate_tiff_in_webp(const uint8_t *data, size_t len,
                                    const uint8_t **out_tiff, size_t *out_len) {
    if (len < 12 || memcmp(data, "RIFF", 4) != 0 || memcmp(data + 8, "WEBP", 4) != 0) {
        return 0;
    }
    size_t pos = 12;
    while (exif_range_ok(pos, 8, len)) {
        const uint8_t *fourcc = data + pos;
        uint32_t chunk_sz = exif_u32_le(data + pos + 4);
        pos += 8;
        if (!exif_range_ok(pos, (size_t)chunk_sz, len)) {
            break;
        }
        if (memcmp(fourcc, "EXIF", 4) == 0) {
            const uint8_t *payload = data + pos;
            size_t payload_len = (size_t)chunk_sz;
            if (payload_len >= 6 && memcmp(payload, "Exif\0\0", 6) == 0) {
                payload += 6;
                payload_len -= 6;
            }
            *out_tiff = payload;
            *out_len  = payload_len;
            return 1;
        }
        size_t padded = (size_t)chunk_sz + ((size_t)chunk_sz & 1u);
        if (!exif_range_ok(pos, padded, len)) {
            break;
        }
        pos += padded;
    }
    return 0;
}

static void exif_parse_container_mem(euimg_exif_t *ex, const uint8_t *data, size_t len) {
    const uint8_t *tiff = NULL;
    size_t tiff_len = 0;

    if (exif_locate_tiff_in_jpeg(data, len, &tiff, &tiff_len) ||
        exif_locate_tiff_in_webp(data, len, &tiff, &tiff_len)) {
        exif_parse_tiff(ex, tiff, tiff_len);
    }
}

/* ---- Internal & Public API ---- */

EUIMG_HIDDEN int euimg_exif_get_orientation_mem(const uint8_t *data, size_t len) {
    if (data == NULL || len < 12) {
        return 1;
    }
    euimg_exif_t ex;
    memset(&ex, 0, sizeof(ex));
    exif_parse_container_mem(&ex, data, len);
    for (int i = 0; i < ex.count; i++) {
        if (strcmp(ex.entries[i].key, "orientation") == 0 && ex.entries[i].type == EUIMG_EXIF_INT) {
            int ori = ex.entries[i].ival;
            if (ori >= 1 && ori <= 8) {
                return ori;
            }
        }
    }
    return 1;
}

euimg_exif_t *euimg_exif_mem(const uint8_t *data, size_t len) {
    if (data == NULL || len == 0) {
        euimg_set_error_internal("euimg_exif_mem: empty or NULL input");
        return NULL;
    }
    euimg_exif_t *ex = (euimg_exif_t *)calloc(1, sizeof(euimg_exif_t));
    if (ex == NULL) {
        euimg_set_error_internal("euimg_exif_mem: out of memory");
        return NULL;
    }
    exif_parse_container_mem(ex, data, len);
    euimg_clear_error();
    return ex;
}

euimg_exif_t *euimg_exif_file(const char *path) {
    if (path == NULL || path[0] == '\0') {
        euimg_set_error_internal("euimg_exif_file: invalid path");
        return NULL;
    }
    uint8_t *buf = NULL;
    size_t len = 0;
    if (!euimg_read_file_bytes(path, &buf, &len)) {
        return NULL;
    }
    euimg_exif_t *ex = euimg_exif_mem(buf, len);
    free(buf);
    return ex;
}

void euimg_exif_free(euimg_exif_t *exif) {
    free(exif);
}

int euimg_exif_count(const euimg_exif_t *exif) {
    if (exif == NULL) {
        return 0;
    }
    return exif->count;
}

const char *euimg_exif_key(const euimg_exif_t *exif, int index) {
    if (exif == NULL || index < 0 || index >= exif->count) {
        return "";
    }
    return exif->entries[index].key;
}

int euimg_exif_type(const euimg_exif_t *exif, int index) {
    if (exif == NULL || index < 0 || index >= exif->count) {
        return 0;
    }
    return exif->entries[index].type;
}

int euimg_exif_int(const euimg_exif_t *exif, int index) {
    if (exif == NULL || index < 0 || index >= exif->count) {
        return 0;
    }
    if (exif->entries[index].type != EUIMG_EXIF_INT) {
        return 0;
    }
    return exif->entries[index].ival;
}

double euimg_exif_double(const euimg_exif_t *exif, int index) {
    if (exif == NULL || index < 0 || index >= exif->count) {
        return 0.0;
    }
    if (exif->entries[index].type != EUIMG_EXIF_DOUBLE) {
        return 0.0;
    }
    return exif->entries[index].dval;
}

const char *euimg_exif_string(const euimg_exif_t *exif, int index) {
    if (exif == NULL || index < 0 || index >= exif->count) {
        return "";
    }
    if (exif->entries[index].type != EUIMG_EXIF_STRING) {
        return "";
    }
    return exif->entries[index].sval;
}
