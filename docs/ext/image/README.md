# eu-image

Self-contained, thread-safe RGBA8 image processing extension for **Threaded Euphoria**, built on vendored `stb` (`stb_image`, `stb_image_write`, `stb_image_resize2`), Google `libwebp v1.6.0` (BSD-3-Clause), and a pure-C99 read-only EXIF parser.

## Highlights

- **Single self-contained native binary:** `lib/libeuimage.so` on Linux, `lib/euimage.dll` on Windows (`-static-libgcc`, native Win32 TLS — zero `libgcc`/`libwinpthread` dependencies), exporting **only `euimg_*` symbols**.
- **Contiguous RGBA8 C buffers:** images live in C memory behind opaque `atom` handles, avoiding Euphoria sequence memory blowup.
- **Idiomatic `in_place = 1` default:** transform routines mutate in place by default (with strong exception safety) or return a new handle when `in_place = 0`, returning `atom` (`handle` or `0` on error).
- **0-based coordinates** (`0 .. width - 1`, `0 .. height - 1`) across all geometry, pixel, and region routines.
- **Safe EXIF & decompression bomb protection:** read-only JPEG `APP1` / WebP `EXIF` parser returning pure `{{key, val}, ...}` sequences (safe across `std/thread.e`), automatic EXIF orientation (`1..8`) on load, automatic EXIF/GPS strip on save, and atomic `16384 x 16384` default dimension limits.

## Supported Formats Matrix

| Format | Constant | Decode | Encode | Alpha | EXIF Read | Notes |
| :--- | :--- | :---: | :---: | :---: | :---: | :--- |
| **PNG** | `IMG_FMT_PNG` (`1`) | Yes | Yes | Yes | — | 8-bit / 16-bit decode to RGBA8; lossless save |
| **JPEG** | `IMG_FMT_JPEG` (`2`) | Yes | Yes | — | Yes (`APP1`) | Baseline & progressive decode; strips EXIF/GPS on save |
| **WebP (Lossy)** | `IMG_FMT_WEBP` (`3`) | Yes | Yes | Yes | Yes (`EXIF`) | Google `libwebp v1.6.0`; strips EXIF/GPS on save |
| **WebP (Lossless)** | `IMG_FMT_WEBP_LOSSLESS` (`4`) | Yes | Yes | Yes | Yes (`EXIF`) | Exact RGBA8 round-trip |
| **BMP** | `IMG_FMT_BMP` (`5`) | Yes | Yes | — | — | Uncompressed Windows Bitmap |
| **TGA** | `IMG_FMT_TGA` (`6`) | Yes | Yes | Yes | — | RLE & uncompressed Truevision TGA |
| **GIF** | — | Yes (1st frame) | — | Yes | — | Still-image RGBA8 decode |
| **Radiance HDR (`.hdr`)** | `IMG_TONEMAP_ACES` / `REINHARD` | Yes | — | — | — | `img_load_hdr` / `img_load_hdr_mem` with ACES / Reinhard + `NaN`/`Inf` guard |

## API Layers

| Layer | Include | Namespace | Purpose & Key Symbols |
| :--- | :--- | :--- | :--- |
| **Layer 1 — Simple & Core** | `include ext/image/image.e` | `img` | `img_load`, `img_load_mem`, `img_load_hdr`, `img_create`, `img_clone`, `img_probe`, `img_save`, `img_save_mem`, `img_crop`, `img_resize`, `img_thumbnail`, `img_fit_cover`, `img_rotate*`, `img_flip*`, `img_paste`, `img_grayscale`, `img_blur`, `img_brightness_contrast`, `img_convert`, `img_make_thumbnail`, `img_free`. Re-exports `pixels.e` and `exif.e`. |
| **Layer 2 — Batch & Zero-Copy Pixels** | `include ext/image/pixels.e` *(via `image.e`)* | `img_pixels` | `img_get_pixel`, `img_set_pixel`, `img_get_row`, `img_set_row`, `img_get_region`, `img_set_region`, `img_to_bytes`, `img_from_bytes`, `img_data_ptr`, `img_byte_size`, `img_fill_rect`. |
| **Layer 2 — Read-Only EXIF** | `include ext/image/exif.e` *(via `image.e`)* | `img_exif` | `img_exif_file`, `img_exif_mem`, `img_exif_get`. |
| **Low-Level FFI Loader** | `include ext/image/loader.e` *(internal)* | `euimage_loader` | Zero-config native discovery (`<eu_root>/lib/`, `$EUDIR/lib/`, `./lib/`), `EU_C_PTR`/`EU_C_SIZE_T`, and `C_EUIMG_*` routine bindings. |

## Quick Start

```euphoria
include ext/image/image.e

atom im = img_load("photo.jpg")
img_thumbnail(im, 800, 800)
img_save(im, "thumb.webp", 85)
img_free(im)
```

## Documentation

- [API Reference](./API.md) — Auto-generated reference grouped by module:
  - [`image.e`](./API.md#imagee) — Core API & Transforms (`namespace img`)
  - [`exif.e`](./API.md#exife) — Read-Only EXIF (`namespace img_exif`)
  - [`pixels.e`](./API.md#pixelse) — Batch & Zero-Copy Pixel Access (`namespace img_pixels`)
  - [`loader.e`](./API.md#loadere) — Low-Level FFI Loader & C Bindings
- [Threading & Concurrency Guide](./THREADING.md) — Safe parallel pipelines with `std/thread.e`
- [Demos](../../../demo/ext/image/README.md) — Progressive runnable examples
