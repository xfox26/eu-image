# eu-image — API Reference

> Auto-generated from `--**` docstrings in `include/ext/image/` by `gen_ext_docs.py`.

## Modules

| Module | Summary | Exports |
| :--- | :--- | :--- |
| [`image.e`](#imagee) | **eu-image — Official Image Processing Extension for Threaded Euphoria** (`namespace img`). | 35 routines, 9 constants |
| [`exif.e`](#exife) | **Read-Only EXIF Metadata** (`namespace img_exif`). | 3 routines, 0 constants |
| [`pixels.e`](#pixelse) | **Layer 2 — Batch & Zero-Copy Pixel Access** (`namespace img_pixels`). | 11 routines, 0 constants |
| [`loader.e`](#loadere) | **Low-Level FFI Loader & C Bindings** (`namespace euimage_loader`). | 9 routines, 60 constants, 1 variable |

## `image.e`

**eu-image — Official Image Processing Extension for Threaded Euphoria** (`namespace img`).

Self-contained RGBA8 image processing built on vendored `stb` (`stb_image`,
`stb_image_write`, `stb_image_resize2`), Google `libwebp v1.6.0`, and a pure-C99
read-only EXIF parser. Automatically re-exports `ext/image/pixels.e` and
`ext/image/exif.e`.

Key conventions:
- **0-based coordinates** (`0 .. width-1`, `0 .. height-1`) everywhere.
- **`in_place = 1` default:** transform routines accept optional `integer in_place = 1`
  as their last parameter and return an `atom` (`handle` on success — the same `im`
  when `in_place = 1`, a new handle when `in_place = 0` — or `0` on error with the
  original `im` left untouched).
- **Decompression bomb protection:** `16384 x 16384` default dimension cap
  (configurable via `img_set_max_dimensions()`).
- **Privacy-safe saving:** saving strips EXIF/GPS metadata automatically.

Quick Start:
```euphoria
include ext/image/image.e

atom im = img_load("photo.jpg")
img_thumbnail(im, 800, 800)
img_save(im, "thumb.webp", 85)
img_free(im)
```

### Constants

| Name | Value | Description |
| :--- | :--- | :--- |
| `IMG_FMT_AUTO` | `0` | Infer output image format from file extension (`img_save` / `img_convert` / `img_make_thumbnail`). |
| `IMG_FMT_PNG` | `1` | Lossless PNG format. |
| `IMG_FMT_JPEG` | `2` | Lossy JPEG format (strips alpha and EXIF/GPS metadata). |
| `IMG_FMT_WEBP` | `3` | Lossy WebP format. |
| `IMG_FMT_WEBP_LOSSLESS` | `4` | Lossless WebP format. |
| `IMG_FMT_BMP` | `5` | Uncompressed Windows BMP format. |
| `IMG_FMT_TGA` | `6` | Uncompressed Truevision TGA format. |
| `IMG_TONEMAP_ACES` | `1` | ACES filmic tone mapping operator for Radiance HDR (default). |
| `IMG_TONEMAP_REINHARD` | `2` | Reinhard global tone mapping operator for Radiance HDR. |

### Routines

#### `img_version`

```euphoria
public function img_version()
```

Return the `eu-image` native library version string.

Returns:
UTF-8 version string (e.g. `"0.1.0"`).

#### `img_last_error`

```euphoria
public function img_last_error()
```

Return the most recent error message recorded on the calling OS thread.

Returns:
UTF-8 error message, or `""` when the last call succeeded.

#### `img_clear_error`

```euphoria
public procedure img_clear_error()
```

Clear the calling OS thread's last error message.

#### `img_set_max_dimensions`

```euphoria
public function img_set_max_dimensions(integer max_w, integer max_h)
```

Set the global maximum allowed image dimensions (decompression bomb protection).
Thread-safe (atomic). Default is `16384 x 16384`.

Parameters:
- `max_w`: maximum width in pixels (`> 0`).
- `max_h`: maximum height in pixels (`> 0`).

Returns:
`1` on success, `0` if `max_w <= 0` or `max_h <= 0`.

#### `img_get_max_dimensions`

```euphoria
public function img_get_max_dimensions()
```

Query the current global maximum allowed image dimensions. Thread-safe.

Returns:
`{max_w, max_h}` integer sequence.

#### `img_create`

```euphoria
public function img_create(integer width, integer height, object fill_rgba = {0, 0, 0, 0})
```

Create a new `width x height` RGBA8 image filled with `fill_rgba`.

Parameters:
- `width`: image width (`> 0`).
- `height`: image height (`> 0`).
- `fill_rgba`: initial color as `{r, g, b}`, `{r, g, b, a}`, or packed `0xRRGGBBAA` (default `{0, 0, 0, 0}`).

Returns:
Non-zero image handle, or `0` on error (check `img_last_error()`).

#### `img_clone`

```euphoria
public function img_clone(atom im)
```

Create an independent deep copy of an existing image handle.

Parameters:
- `im`: source image handle.

Returns:
New image handle, or `0` on error.

#### `img_load`

```euphoria
public function img_load(sequence path, integer auto_orient = 1)
```

Load an image file (PNG, JPEG, WebP, BMP, TGA, or GIF) into an RGBA8 buffer.

Parameters:
- `path`: UTF-8 file path.
- `auto_orient`: when non-zero (default `1`), applies EXIF orientation (`1..8`) automatically.

Returns:
Non-zero image handle, or `0` on error (check `img_last_error()`).

#### `img_load_mem`

```euphoria
public function img_load_mem(sequence data, integer auto_orient = 1)
```

Decode an image from an in-memory byte sequence (PNG, JPEG, WebP, BMP, TGA, or GIF).

Parameters:
- `data`: encoded image bytes.
- `auto_orient`: when non-zero (default `1`), applies EXIF orientation (`1..8`) automatically.

Returns:
Non-zero image handle, or `0` on error.

#### `img_load_hdr`

```euphoria
public function img_load_hdr(sequence path, atom exposure = 1.0, integer tonemap_op = IMG_TONEMAP_ACES)
```

Load a Radiance HDR (`.hdr`) file with tone mapping and linear-to-sRGB conversion.

Parameters:
- `path`: UTF-8 `.hdr` file path.
- `exposure`: positive finite linear exposure multiplier (default `1.0`).
- `tonemap_op`: `IMG_TONEMAP_ACES` (default `1`) or `IMG_TONEMAP_REINHARD` (`2`).

Returns:
Non-zero RGBA8 image handle, or `0` on error.

#### `img_load_hdr_mem`

```euphoria
public function img_load_hdr_mem(sequence data, atom exposure = 1.0, integer tonemap_op = IMG_TONEMAP_ACES)
```

Decode a Radiance HDR (`.hdr`) byte sequence with tone mapping and linear-to-sRGB conversion.

Parameters:
- `data`: raw `.hdr` file bytes.
- `exposure`: positive finite linear exposure multiplier (default `1.0`).
- `tonemap_op`: `IMG_TONEMAP_ACES` (default `1`) or `IMG_TONEMAP_REINHARD` (`2`).

Returns:
Non-zero RGBA8 image handle, or `0` on error.

#### `img_probe`

```euphoria
public function img_probe(sequence path)
```

Inspect image metadata from disk without decoding pixel data.

Parameters:
- `path`: UTF-8 file path.

Returns:
`{width, height, channels, is_hdr}` sequence on success, or `-1` on error.

#### `img_probe_mem`

```euphoria
public function img_probe_mem(sequence data)
```

Inspect image metadata from memory without decoding pixel data.

Parameters:
- `data`: encoded image byte sequence.

Returns:
`{width, height, channels, is_hdr}` sequence on success, or `-1` on error.

#### `img_width`

```euphoria
public function img_width(atom im)
```

Return the width of an image in pixels (`0` if invalid handle).

Parameters:
- `im`: image handle.

Returns:
Integer pixel width.

#### `img_height`

```euphoria
public function img_height(atom im)
```

Return the height of an image in pixels (`0` if invalid handle).

Parameters:
- `im`: image handle.

Returns:
Integer pixel height.

#### `img_info`

```euphoria
public function img_info(atom im)
```

Return `{width, height}` of an open image handle.

Parameters:
- `im`: image handle.

Returns:
`{width, height}` sequence, or `-1` if `im` is invalid (`0`).

#### `img_free`

```euphoria
public procedure img_free(atom im)
```

Free an image handle (`0`-safe).

Parameters:
- `im`: image handle to release.

#### `img_save`

```euphoria
public function img_save(atom im, sequence path, integer quality = 0, integer fmt = IMG_FMT_AUTO)
```

Encode and save an image to disk. Strips EXIF/GPS metadata automatically.

Parameters:
- `im`: image handle.
- `path`: destination UTF-8 file path.
- `quality`: `1..100` for JPEG/WebP, or `0` for format default (`90` JPEG, `85` WebP).
- `fmt`: `IMG_FMT_AUTO` (default, inferred from extension) or concrete `IMG_FMT_*`.

Returns:
`1` on success, `0` on error (check `img_last_error()`).

#### `img_save_mem`

```euphoria
public function img_save_mem(atom im, integer fmt = IMG_FMT_PNG, integer quality = 0)
```

Encode an image into a byte sequence in memory. Strips EXIF/GPS metadata automatically.

Parameters:
- `im`: image handle.
- `fmt`: concrete `IMG_FMT_*` (`IMG_FMT_PNG` default; `IMG_FMT_AUTO` is invalid here).
- `quality`: `1..100` for JPEG/WebP, or `0` for format default.

Returns:
Encoded byte sequence on success, or `-1` on error.

#### `img_crop`

```euphoria
public function img_crop(atom im, integer x, integer y, integer w, integer h, integer in_place = 1)
```

Crop an image to the 0-based rectangle `(x, y, w, h)`.

Parameters:
- `im`: image handle.
- `x`: 0-based left edge.
- `y`: 0-based top edge.
- `w`: crop width (`> 0`).
- `h`: crop height (`> 0`).
- `in_place`: `1` (default) mutates `im` and returns `im`; `0` returns a new handle.

Returns:
Image handle on success, or `0` on error (leaving original `im` intact).

#### `img_resize`

```euphoria
public function img_resize(atom im, integer new_w, integer new_h, integer in_place = 1)
```

Resize an image using sRGB-aware high-quality resampling (`stb_image_resize2`).

Parameters:
- `im`: image handle.
- `new_w`: target width (`> 0`).
- `new_h`: target height (`> 0`).
- `in_place`: `1` (default) mutates `im`; `0` returns a new handle.

Returns:
Image handle on success, or `0` on error (leaving original `im` intact).

#### `img_thumbnail`

```euphoria
public function img_thumbnail(atom im, integer max_w, integer max_h, integer in_place = 1)
```

Shrink an image proportionally to fit inside `max_w x max_h` (never upscales).

Parameters:
- `im`: image handle.
- `max_w`: maximum bounding width (`> 0`).
- `max_h`: maximum bounding height (`> 0`).
- `in_place`: `1` (default) mutates `im`; `0` returns a new handle.

Returns:
Image handle on success, or `0` on error.

#### `img_fit_cover`

```euphoria
public function img_fit_cover(atom im, integer target_w, integer target_h, integer in_place = 1)
```

Scale proportionally and center-crop so the image exactly covers `target_w x target_h`.

Parameters:
- `im`: image handle.
- `target_w`: exact output width (`> 0`).
- `target_h`: exact output height (`> 0`).
- `in_place`: `1` (default) mutates `im`; `0` returns a new handle.

Returns:
Image handle on success, or `0` on error.

#### `img_rotate_90`

```euphoria
public function img_rotate_90(atom im, integer in_place = 1)
```

Rotate an image 90 degrees clockwise.

Parameters:
- `im`: image handle.
- `in_place`: `1` (default) mutates `im`; `0` returns a new handle.

Returns:
Image handle on success, or `0` on error.

#### `img_rotate_180`

```euphoria
public function img_rotate_180(atom im, integer in_place = 1)
```

Rotate an image 180 degrees.

Parameters:
- `im`: image handle.
- `in_place`: `1` (default) mutates `im`; `0` returns a new handle.

Returns:
Image handle on success, or `0` on error.

#### `img_rotate_270`

```euphoria
public function img_rotate_270(atom im, integer in_place = 1)
```

Rotate an image 270 degrees clockwise (90 degrees counter-clockwise).

Parameters:
- `im`: image handle.
- `in_place`: `1` (default) mutates `im`; `0` returns a new handle.

Returns:
Image handle on success, or `0` on error.

#### `img_rotate`

```euphoria
public function img_rotate(atom im, atom angle_deg, object bg_rgba = {0, 0, 0, 0}, integer in_place = 1)
```

Rotate an image clockwise by an arbitrary angle using bilinear interpolation.
Expands the output canvas to fit the rotated bounding box.

Parameters:
- `im`: image handle.
- `angle_deg`: clockwise rotation angle in degrees.
- `bg_rgba`: background fill color `{r, g, b}`, `{r, g, b, a}`, or `0xRRGGBBAA` (default `{0, 0, 0, 0}`).
- `in_place`: `1` (default) mutates `im`; `0` returns a new handle.

Returns:
Image handle on success, or `0` on error.

#### `img_flip_h`

```euphoria
public function img_flip_h(atom im, integer in_place = 1)
```

Flip an image horizontally (mirror left-to-right).

Parameters:
- `im`: image handle.
- `in_place`: `1` (default) mutates `im`; `0` returns a new handle.

Returns:
Image handle on success, or `0` on error.

#### `img_flip_v`

```euphoria
public function img_flip_v(atom im, integer in_place = 1)
```

Flip an image vertically (mirror top-to-bottom).

Parameters:
- `im`: image handle.
- `in_place`: `1` (default) mutates `im`; `0` returns a new handle.

Returns:
Image handle on success, or `0` on error.

#### `img_paste`

```euphoria
public function img_paste(atom dst, atom src, integer dst_x = 0, integer dst_y = 0, atom opacity = 1.0, integer in_place = 1)
```

Composite `src` onto `dst` at `(dst_x, dst_y)` using Porter-Duff `source-over` blending.
Clips cleanly when `src` extends outside `dst`.

Parameters:
- `dst`: destination image handle.
- `src`: source image handle (may equal `dst`).
- `dst_x`: 0-based destination X offset (default `0`).
- `dst_y`: 0-based destination Y offset (default `0`).
- `opacity`: opacity multiplier in `0.0 .. 1.0` (default `1.0`).
- `in_place`: `1` (default) mutates `dst`; `0` returns a new handle.

Returns:
Image handle on success, or `0` on error.

#### `img_grayscale`

```euphoria
public function img_grayscale(atom im, integer in_place = 1)
```

Convert an image to Rec.709 grayscale (`0.2126*R + 0.7152*G + 0.0722*B`), preserving alpha.

Parameters:
- `im`: image handle.
- `in_place`: `1` (default) mutates `im`; `0` returns a new handle.

Returns:
Image handle on success, or `0` on error.

#### `img_blur`

```euphoria
public function img_blur(atom im, atom radius = 2.0, integer in_place = 1)
```

Apply a fast separable 3-pass alpha-premultiplied blur approximating Gaussian blur.

Parameters:
- `im`: image handle.
- `radius`: non-negative finite blur radius (default `2.0`).
- `in_place`: `1` (default) mutates `im`; `0` returns a new handle.

Returns:
Image handle on success, or `0` on error.

#### `img_brightness_contrast`

```euphoria
public function img_brightness_contrast(atom im, atom brightness = 0.0, atom contrast = 0.0, integer in_place = 1)
```

Adjust image brightness (`-1.0 .. 1.0`) and contrast (`>= -1.0`), preserving alpha.

Parameters:
- `im`: image handle.
- `brightness`: additive brightness shift (`0.0` = unchanged).
- `contrast`: contrast adjustment (`0.0` = unchanged, `-1.0` = flat mid-gray).
- `in_place`: `1` (default) mutates `im`; `0` returns a new handle.

Returns:
Image handle on success, or `0` on error.

#### `img_convert`

```euphoria
public function img_convert(sequence src_path, sequence dst_path, integer quality = 0, integer fmt = IMG_FMT_AUTO, integer auto_orient = 1)
```

Convert an image file from `src_path` to `dst_path` in one call.
Automatically applies EXIF orientation and strips EXIF/GPS metadata on save.

Parameters:
- `src_path`: source UTF-8 image file path.
- `dst_path`: destination UTF-8 image file path.
- `quality`: `1..100` for JPEG/WebP, or `0` for format default.
- `fmt`: `IMG_FMT_AUTO` (default) or concrete `IMG_FMT_*`.
- `auto_orient`: non-zero (default `1`) to apply EXIF orientation.

Returns:
`1` on success, `0` on error (check `img_last_error()`).

#### `img_make_thumbnail`

```euphoria
public function img_make_thumbnail(sequence src_path, sequence dst_path, integer max_w, integer max_h, integer quality = 85, integer fmt = IMG_FMT_AUTO)
```

Load `src_path`, shrink proportionally to fit within `max_w x max_h`, and save to `dst_path` in one call.

Parameters:
- `src_path`: source UTF-8 image file path.
- `dst_path`: destination UTF-8 image file path.
- `max_w`: maximum thumbnail width (`> 0`).
- `max_h`: maximum thumbnail height (`> 0`).
- `quality`: `1..100` for JPEG/WebP (default `85`).
- `fmt`: `IMG_FMT_AUTO` (default) or concrete `IMG_FMT_*`.

Returns:
`1` on success, `0` on error (check `img_last_error()`).

## `exif.e`

**Read-Only EXIF Metadata** (`namespace img_exif`).

Extracts safe, read-only EXIF metadata from JPEG `APP1` and WebP RIFF `EXIF`
containers (`II` little-endian and `MM` big-endian TIFF IFDs) into pure
Euphoria `{{key, val}, ...}` sequences — zero `std/map.e` handles, natively
safe to pass across `thread_create()`, `chan_send()`, and `shared_freeze()`.
Automatically re-exported by `ext/image/image.e`.

### Routines

#### `img_exif_file`

```euphoria
public function img_exif_file(sequence path)
```

Read EXIF metadata from an image file (JPEG `APP1` or WebP `EXIF`).

Parameters:
- `path`: UTF-8 file path.

Returns:
Sequence of `{{key, val}, ...}` pairs (`{}` when the image contains no EXIF),
or `-1` on I/O or invalid-path error (check `img_last_error()`).

Recognized keys: `"orientation"`, `"make"`, `"model"`, `"software"`,
`"datetime"`, `"iso"`, `"fnumber"`, `"exposure_time"`, `"focal_length"`,
`"gps_lat"`, `"gps_lon"`, `"gps_alt"`.

Example:
```euphoria
object exif = img_exif_file("photo.jpg")
if sequence(exif) then
    integer ori = img_exif_get(exif, "orientation", 1)
end if
```

#### `img_exif_mem`

```euphoria
public function img_exif_mem(sequence data)
```

Read EXIF metadata from an in-memory encoded image byte sequence.

Parameters:
- `data`: raw encoded JPEG/WebP/PNG/etc. byte sequence.

Returns:
Sequence of `{{key, val}, ...}` pairs (`{}` when no EXIF is present),
or `-1` on invalid/empty input.

#### `img_exif_get`

```euphoria
public function img_exif_get(object exif, sequence key, object default_val = 0)
```

Look up `key` in an EXIF `{{key, val}, ...}` sequence returned by `img_exif_file()`
or `img_exif_mem()`.

Parameters:
- `exif`: EXIF sequence (or `-1` error sentinel).
- `key`: field name (e.g. `"orientation"`, `"make"`, `"gps_lat"`).
- `default_val`: fallback value returned when `exif` is an atom or `key` is absent.

Returns:
Associated EXIF value if found, otherwise `default_val`.

## `pixels.e`

**Layer 2 — Batch & Zero-Copy Pixel Access** (`namespace img_pixels`).

Provides 0-based pixel, row, rectangle, full-buffer, and raw zero-copy pointer
access to RGBA8 C image buffers. Automatically re-exported by `ext/image/image.e`.

All coordinates are `0`-based (`0 .. width-1`, `0 .. height-1`), and pixel
bytes are laid out in contiguous row-major `RGBA` order (`4` bytes per pixel).

**Thread-safety note:** do not mutate the same image handle concurrently from
multiple threads without external synchronization.

### Routines

#### `img_get_pixel`

```euphoria
public function img_get_pixel(atom im, integer x, integer y)
```

Read a single RGBA pixel at 0-based coordinates `(x, y)`.

Parameters:
- `im`: image handle.
- `x`: 0-based horizontal coordinate (`0 .. width - 1`).
- `y`: 0-based vertical coordinate (`0 .. height - 1`).

Returns:
`{r, g, b, a}` sequence (`0..255`), or `-1` on invalid handle or out-of-bounds coordinates.

Example:
```euphoria
object px = img_get_pixel(im, 0, 0)
if sequence(px) then
    printf(1, "RGBA = %d,%d,%d,%d\n", px)
end if
```

#### `img_set_pixel`

```euphoria
public function img_set_pixel(atom im, integer x, integer y, object rgba)
```

Write a single RGBA pixel at 0-based coordinates `(x, y)`.

Parameters:
- `im`: image handle.
- `x`: 0-based horizontal coordinate (`0 .. width - 1`).
- `y`: 0-based vertical coordinate (`0 .. height - 1`).
- `rgba`: `{r, g, b}`, `{r, g, b, a}`, or packed `0xRRGGBBAA` color.

Returns:
`1` on success, `0` on invalid handle, out-of-bounds coordinates, or invalid color.

#### `img_get_row`

```euphoria
public function img_get_row(atom im, integer y)
```

Copy an entire horizontal scanline `y` (`width * 4` RGBA bytes).

Parameters:
- `im`: image handle.
- `y`: 0-based row index (`0 .. height - 1`).

Returns:
Flat sequence of `width * 4` byte values (`0..255`), or `-1` on error.

#### `img_set_row`

```euphoria
public function img_set_row(atom im, integer y, sequence rgba_bytes)
```

Overwrite horizontal scanline `y` from a flat `width * 4` RGBA byte sequence.

Parameters:
- `im`: image handle.
- `y`: 0-based row index (`0 .. height - 1`).
- `rgba_bytes`: flat sequence of `width * 4` byte values (`0..255`).

Returns:
`1` on success, `0` on invalid handle, out-of-bounds `y`, or wrong byte length.

#### `img_get_region`

```euphoria
public function img_get_region(atom im, integer x, integer y, integer w, integer h)
```

Copy a rectangular sub-region `(x, y, w, h)` into a flat `w * h * 4` RGBA byte sequence.

Parameters:
- `im`: image handle.
- `x`: 0-based left edge.
- `y`: 0-based top edge.
- `w`: region width in pixels (`> 0`).
- `h`: region height in pixels (`> 0`).

Returns:
Flat sequence of `w * h * 4` bytes, or `-1` on invalid handle or out-of-bounds rectangle.

#### `img_set_region`

```euphoria
public function img_set_region(atom im, integer x, integer y, integer w, integer h, sequence rgba_bytes)
```

Overwrite a rectangular sub-region `(x, y, w, h)` from a flat `w * h * 4` RGBA byte sequence.

Parameters:
- `im`: image handle.
- `x`: 0-based left edge.
- `y`: 0-based top edge.
- `w`: region width in pixels (`> 0`).
- `h`: region height in pixels (`> 0`).
- `rgba_bytes`: flat sequence of at least `w * h * 4` byte values.

Returns:
`1` on success, `0` on invalid handle, out-of-bounds rectangle, or undersized buffer.

#### `img_to_bytes`

```euphoria
public function img_to_bytes(atom im)
```

Copy the entire image buffer into a flat RGBA8 byte sequence (`width * height * 4` bytes).

Parameters:
- `im`: image handle.

Returns:
Flat sequence of `width * height * 4` bytes, or `-1` on invalid handle.

#### `img_from_bytes`

```euphoria
public function img_from_bytes(atom im, sequence rgba_bytes)
```

Overwrite the entire image buffer from a flat RGBA8 byte sequence (`width * height * 4` bytes).

Parameters:
- `im`: image handle.
- `rgba_bytes`: flat sequence of `width * height * 4` byte values.

Returns:
`1` on success, `0` on invalid handle or undersized buffer.

#### `img_data_ptr`

```euphoria
public function img_data_ptr(atom im)
```

Return the raw C pointer to the contiguous RGBA8 pixel buffer for zero-copy access.

Warning: the pointer is invalidated by `img_free(im)` or any `in_place = 1`
dimension-changing operation (`img_resize`, `img_crop`, `img_rotate*`, etc.).

Parameters:
- `im`: image handle.

Returns:
Memory address (`uint8_t *`), or `0` if `im` is invalid.

#### `img_byte_size`

```euphoria
public function img_byte_size(atom im)
```

Return the byte size of the contiguous RGBA8 pixel buffer (`width * height * 4`).

Parameters:
- `im`: image handle.

Returns:
Byte size (`atom`), or `0` if `im` is invalid.

#### `img_fill_rect`

```euphoria
public function img_fill_rect(atom im, integer x, integer y, integer w, integer h, object rgba)
```

Fill a 0-based rectangle `(x, y, w, h)` directly in the image buffer with a solid RGBA color.

Parameters:
- `im`: image handle.
- `x`: 0-based left edge.
- `y`: 0-based top edge.
- `w`: rectangle width (`> 0`).
- `h`: rectangle height (`> 0`).
- `rgba`: `{r, g, b}`, `{r, g, b, a}`, or packed `0xRRGGBBAA` color.

Returns:
`1` on success, `0` on invalid handle, out-of-bounds rectangle, or invalid color.

## `loader.e`

**Low-Level FFI Loader & C Bindings** (`namespace euimage_loader`).

Handles zero-config native library discovery (`<eu_root>/lib/`, `$EUDIR/lib/`, `./lib/`,
OS fallback — never calls `SetDllDirectoryW`), captures `dlerror()` diagnostics on Unix,
defines portable cross-architecture C types (`EU_C_PTR`, `EU_C_SIZE_T`), and binds all
53 flat `euimg_*` C shim functions (`C_EUIMG_*`).

Most applications should `include ext/image/image.e` instead of importing this module directly.

### Variables

| Name | Type | Default | Description |
| :--- | :--- | :--- | :--- |
| `euimage_dll` | `atom` | `0` | Cached native shared-library handle returned by `open_dll()` (`libeuimage.so` / `euimage.dll`). Populated lazily on first call to `get_euimage_dll()`. |

### Constants

| Name | Value | Description |
| :--- | :--- | :--- |
| `EU_C_PTR` | `C_POINTER / C_UINT` | Pointer-width unsigned integer FFI type (`C_POINTER`; 64-bit on `BITS64`, 32-bit on `BITS32`). Pointer-width unsigned integer FFI type (`C_UINT` on 32-bit targets). |
| `EU_C_SIZE_T` | `C_POINTER / C_UINT` | Exact 64-bit unsigned `size_t` (`std/dll.e`'s `C_SIZE_T` is 32-bit on Windows x64). Exact 32-bit unsigned `size_t`. |
| `EU_PTR_BYTES` | `8 / 4` | Byte width of a C pointer (`8` on `BITS64`, `4` on `BITS32`). Byte width of a C pointer (`4` on `BITS32`). |
| `EU_SIZE_T_BYTES` | `8 / 4` | Byte width of `size_t` (`8` on `BITS64`, `4` on `BITS32`). Byte width of `size_t` (`4` on `BITS32`). |
| `EUIMG_EXIF_INT` | `1` | EXIF entry value type: signed 32-bit integer. |
| `EUIMG_EXIF_DOUBLE` | `2` | EXIF entry value type: IEEE-754 double-precision float. |
| `EUIMG_EXIF_STRING` | `3` | EXIF entry value type: UTF-8 string. |
| `C_EUIMG_VERSION` | — | C binding: `const char *euimg_version(void)`. |
| `C_EUIMG_LAST_ERROR` | — | C binding: `const char *euimg_last_error(void)`. |
| `C_EUIMG_CLEAR_ERROR` | — | C binding: `void euimg_clear_error(void)`. |
| `C_EUIMG_SET_MAX_DIMS` | — | C binding: `int euimg_set_max_dimensions(int max_w, int max_h)`. |
| `C_EUIMG_GET_MAX_DIMS` | — | C binding: `void euimg_get_max_dimensions(int *out_w, int *out_h)`. |
| `C_EUIMG_CREATE` | — | C binding: `euimg_image_t *euimg_create(int w, int h, uint8_t r, uint8_t g, uint8_t b, uint8_t a)`. |
| `C_EUIMG_CLONE` | — | C binding: `euimg_image_t *euimg_clone(const euimg_image_t *img)`. |
| `C_EUIMG_LOAD` | — | C binding: `euimg_image_t *euimg_load(const char *path, int auto_orient)`. |
| `C_EUIMG_LOAD_MEM` | — | C binding: `euimg_image_t *euimg_load_mem(const uint8_t *data, size_t len, int auto_orient)`. |
| `C_EUIMG_LOAD_HDR` | — | C binding: `euimg_image_t *euimg_load_hdr(const char *path, float exposure, int tonemap_op)`. |
| `C_EUIMG_LOAD_HDR_MEM` | — | C binding: `euimg_image_t *euimg_load_hdr_mem(const uint8_t *data, size_t len, float exposure, int tonemap_op)`. |
| `C_EUIMG_PROBE` | — | C binding: `int euimg_probe(const char *path, int *out_w, int *out_h, int *out_ch, int *out_hdr)`. |
| `C_EUIMG_PROBE_MEM` | — | C binding: `int euimg_probe_mem(const uint8_t *data, size_t len, int *out_w, int *out_h, int *out_ch, int *out_hdr)`. |
| `C_EUIMG_FREE` | — | C binding: `void euimg_free(euimg_image_t *img)`. |
| `C_EUIMG_WIDTH` | — | C binding: `int euimg_width(const euimg_image_t *img)`. |
| `C_EUIMG_HEIGHT` | — | C binding: `int euimg_height(const euimg_image_t *img)`. |
| `C_EUIMG_SAVE` | — | C binding: `int euimg_save(const euimg_image_t *img, const char *path, int fmt, int quality)`. |
| `C_EUIMG_SAVE_MEM` | — | C binding: `int euimg_save_mem(const euimg_image_t *img, int fmt, int quality, uint8_t **out_data, size_t *out_len)`. |
| `C_EUIMG_FREE_MEM` | — | C binding: `void euimg_free_mem(void *ptr)`. |
| `C_EUIMG_CROP` | — | C binding: `euimg_image_t *euimg_crop(euimg_image_t *img, int x, int y, int w, int h, int in_place)`. |
| `C_EUIMG_RESIZE` | — | C binding: `euimg_image_t *euimg_resize(euimg_image_t *img, int new_w, int new_h, int in_place)`. |
| `C_EUIMG_THUMBNAIL` | — | C binding: `euimg_image_t *euimg_thumbnail(euimg_image_t *img, int max_w, int max_h, int in_place)`. |
| `C_EUIMG_FIT_COVER` | — | C binding: `euimg_image_t *euimg_fit_cover(euimg_image_t *img, int target_w, int target_h, int in_place)`. |
| `C_EUIMG_ROTATE_90` | — | C binding: `euimg_image_t *euimg_rotate_90(euimg_image_t *img, int in_place)`. |
| `C_EUIMG_ROTATE_180` | — | C binding: `euimg_image_t *euimg_rotate_180(euimg_image_t *img, int in_place)`. |
| `C_EUIMG_ROTATE_270` | — | C binding: `euimg_image_t *euimg_rotate_270(euimg_image_t *img, int in_place)`. |
| `C_EUIMG_ROTATE` | — | C binding: `euimg_image_t *euimg_rotate(euimg_image_t *img, double angle_deg, uint8_t r, uint8_t g, uint8_t b, uint8_t a, int in_place)`. |
| `C_EUIMG_FLIP_H` | — | C binding: `euimg_image_t *euimg_flip_h(euimg_image_t *img, int in_place)`. |
| `C_EUIMG_FLIP_V` | — | C binding: `euimg_image_t *euimg_flip_v(euimg_image_t *img, int in_place)`. |
| `C_EUIMG_PASTE` | — | C binding: `euimg_image_t *euimg_paste(euimg_image_t *dst, const euimg_image_t *src, int dst_x, int dst_y, double opacity, int in_place)`. |
| `C_EUIMG_GRAYSCALE` | — | C binding: `euimg_image_t *euimg_grayscale(euimg_image_t *img, int in_place)`. |
| `C_EUIMG_BLUR` | — | C binding: `euimg_image_t *euimg_blur(euimg_image_t *img, float radius, int in_place)`. |
| `C_EUIMG_BRIGHTNESS_CONTRAST` | — | C binding: `euimg_image_t *euimg_brightness_contrast(euimg_image_t *img, float brightness, float contrast, int in_place)`. |
| `C_EUIMG_GET_PIXEL` | — | C binding: `int euimg_get_pixel(const euimg_image_t *img, int x, int y, uint8_t *r, uint8_t *g, uint8_t *b, uint8_t *a)`. |
| `C_EUIMG_SET_PIXEL` | — | C binding: `int euimg_set_pixel(euimg_image_t *img, int x, int y, uint8_t r, uint8_t g, uint8_t b, uint8_t a)`. |
| `C_EUIMG_GET_ROW` | — | C binding: `int euimg_get_row(const euimg_image_t *img, int y, uint8_t *out_rgba, size_t buf_bytes)`. |
| `C_EUIMG_SET_ROW` | — | C binding: `int euimg_set_row(euimg_image_t *img, int y, const uint8_t *in_rgba, size_t buf_bytes)`. |
| `C_EUIMG_GET_REGION` | — | C binding: `int euimg_get_region(const euimg_image_t *img, int x, int y, int w, int h, uint8_t *out_rgba, size_t buf_bytes)`. |
| `C_EUIMG_SET_REGION` | — | C binding: `int euimg_set_region(euimg_image_t *img, int x, int y, int w, int h, const uint8_t *in_rgba, size_t buf_bytes)`. |
| `C_EUIMG_TO_BYTES` | — | C binding: `int euimg_to_bytes(const euimg_image_t *img, uint8_t *out_rgba, size_t buf_bytes)`. |
| `C_EUIMG_FROM_BYTES` | — | C binding: `int euimg_from_bytes(euimg_image_t *img, const uint8_t *in_rgba, size_t buf_bytes)`. |
| `C_EUIMG_DATA_PTR` | — | C binding: `uint8_t *euimg_data_ptr(euimg_image_t *img)`. |
| `C_EUIMG_BYTE_SIZE` | — | C binding: `size_t euimg_byte_size(const euimg_image_t *img)`. |
| `C_EUIMG_FILL_RECT` | — | C binding: `int euimg_fill_rect(euimg_image_t *img, int x, int y, int w, int h, uint8_t r, uint8_t g, uint8_t b, uint8_t a)`. |
| `C_EUIMG_EXIF_FILE` | — | C binding: `euimg_exif_t *euimg_exif_file(const char *path)`. |
| `C_EUIMG_EXIF_MEM` | — | C binding: `euimg_exif_t *euimg_exif_mem(const uint8_t *data, size_t len)`. |
| `C_EUIMG_EXIF_FREE` | — | C binding: `void euimg_exif_free(euimg_exif_t *exif)`. |
| `C_EUIMG_EXIF_COUNT` | — | C binding: `int euimg_exif_count(const euimg_exif_t *exif)`. |
| `C_EUIMG_EXIF_KEY` | — | C binding: `const char *euimg_exif_key(const euimg_exif_t *exif, int index)`. |
| `C_EUIMG_EXIF_TYPE` | — | C binding: `int euimg_exif_type(const euimg_exif_t *exif, int index)`. |
| `C_EUIMG_EXIF_INT` | — | C binding: `int euimg_exif_int(const euimg_exif_t *exif, int index)`. |
| `C_EUIMG_EXIF_DOUBLE` | — | C binding: `double euimg_exif_double(const euimg_exif_t *exif, int index)`. |
| `C_EUIMG_EXIF_STRING` | — | C binding: `const char *euimg_exif_string(const euimg_exif_t *exif, int index)`. |

### Routines

#### `last_load_error`

```euphoria
public function last_load_error()
```

Return the most recent `open_dll()` / `dlerror()` diagnostic captured by `load_ext_library()`.

Returns:
Diagnostic string, or `""` if no failure occurred.

#### `load_ext_library`

```euphoria
public function load_ext_library(sequence candidates, sequence display_name)
```

Locate and open a shared library using the canonical zero-config Bundle search order
(`<eu_root>/lib/`, `$EUDIR/lib/`, `./lib/`, then OS standard loader fallback).
Never calls `SetDllDirectoryW` (thread-safe).

Parameters:
- `candidates`: sequence of candidate library filenames.
- `display_name`: human-readable package label for diagnostics.

Returns:
Non-zero shared library handle from `open_dll()`, or `0` if loading failed.

#### `c_sym`

```euphoria
public function c_sym(sequence name)
```

Apply the `'+'` `cdecl` symbol prefix automatically on Windows 32-bit builds (`[EINS-002]`).

Parameters:
- `name`: bare C export symbol name (e.g. `"euimg_load"`).

Returns:
`"+" & name` on Windows 32-bit, or `name` unchanged on all other platforms.

#### `get_euimage_dll`

```euphoria
public function get_euimage_dll()
```

Lazily load and return the native `eu-image` shared library handle.
Aborts with an error message on `stderr` if the library cannot be loaded.

Returns:
Non-zero shared library handle (`libeuimage.so` on Linux, `euimage.dll` on Windows).

#### `euimage_bind_func`

```euphoria
public function euimage_bind_func(sequence name, sequence args, atom ret)
```

Bind a C function exported by `euimage` using portable `cdecl` naming.

Parameters:
- `name`: C export symbol name (without `'+'` prefix).
- `args`: sequence of `std/dll.e` parameter type constants.
- `ret`: `std/dll.e` return type constant.

Returns:
Integer C routine ID suitable for `c_func()`.

#### `euimage_bind_proc`

```euphoria
public function euimage_bind_proc(sequence name, sequence args)
```

Bind a C procedure (`void` function) exported by `euimage` using portable `cdecl` naming.

Parameters:
- `name`: C export symbol name (without `'+'` prefix).
- `args`: sequence of `std/dll.e` parameter type constants.

Returns:
Integer C routine ID suitable for `c_proc()`.

#### `peek_ptr`

```euphoria
public function peek_ptr(atom addr)
```

Read a pointer-sized unsigned value from memory address `addr` (`8` bytes on 64-bit, `4` bytes on 32-bit).

Parameters:
- `addr`: native memory address holding a C pointer.

Returns:
Unsigned pointer value (`atom`).

#### `peek_size_t`

```euphoria
public function peek_size_t(atom addr)
```

Read a `size_t` unsigned value from memory address `addr` (`8` bytes on 64-bit, `4` bytes on 32-bit).

Parameters:
- `addr`: native memory address holding a C `size_t`.

Returns:
Unsigned size value (`atom`).

#### `parse_rgba`

```euphoria
public function parse_rgba(object rgba)
```

Normalize a color argument (`{r, g, b}`, `{r, g, b, a}`, or packed `0xRRGGBBAA`) into `{r, g, b, a}`.

Parameters:
- `rgba`: 3- or 4-element `0..255` sequence, or packed 32-bit `0xRRGGBBAA` atom.

Returns:
Normalized `{r, g, b, a}` sequence on success, or `-1` if `rgba` is invalid.
