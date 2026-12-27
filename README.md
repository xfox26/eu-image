# eu-image

Self-contained, thread-safe image processing extension for **Threaded Euphoria** (`stb` + `libwebp` + read-only EXIF + HDR tone mapping).

> **Status:** Workspace initialized — ready for Phase 1 implementation (`~/eu-ecosystem/prompts/08_eu_image.md`).

## Highlights (Planned v1)

- Contiguous RGBA8 pixel buffers kept in C memory via opaque handles (zero sequence explosion)
- Self-contained native library (`lib/libeuimage.so` / `lib/euimage.dll`) exporting only `euimg_*` symbols
- **Formats:** PNG, JPEG, WebP (lossy & lossless), BMP, TGA, GIF (decode), Radiance HDR (ACES / Reinhard tone mapping)
- **Geometry & Filters:** `crop`, `resize` (sRGB-aware `stb_image_resize2`), `thumbnail`, `fit_cover`, `rotate_90/180/270`, `rotate` (bilinear), `flip_h/v`, `paste` (Porter-Duff `source-over`), `grayscale`, `blur`, `brightness_contrast` — supporting both `in_place = 1` (default) and `in_place = 0`
- **Batch & Zero-Copy Pixel Access:** `img_get_row`/`set_row`, `img_get_region`/`set_region`, `img_to_bytes`/`from_bytes`, `img_data_ptr`/`byte_size`, `img_fill_rect`
- **EXIF:** safe read-only JPEG `APP1` & WebP `EXIF` parser returning thread-safe `{{key, val}, ...}` pairs, automatic orientation on load, and automatic EXIF/GPS strip on save

## Quick Start

```euphoria
include ext/image/image.e

atom im = img_load("photo.jpg")
img_thumbnail(im, 800, 800)
img_save(im, "thumb.webp", 85)
img_free(im)
```

## Documentation

- [Overview & Format Matrix](docs/ext/image/README.md)
- [API Reference](docs/ext/image/API.md)
- [Threading & Concurrency Guide](docs/ext/image/THREADING.md)
- [Demos](demo/ext/image/README.md)

## License

MIT — see [LICENSE](LICENSE) and [THIRD_PARTY_NOTICES.txt](THIRD_PARTY_NOTICES.txt).
