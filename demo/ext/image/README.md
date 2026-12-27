# eu-image Demos

Progressive, runnable examples demonstrating **eu-image** (`namespace img`),
EXIF reading, Radiance HDR tone mapping, and parallel batch pipelines with `std/thread.e`.

Bundled sample assets in [`assets/`](assets/):
- `sample_photo.jpg` — 120x160 synthetic JPEG with `APP1` EXIF metadata (`orientation = 6`, camera info, GPS)
- `sample_badge.png` — 64x64 RGBA transparent circular overlay badge
- `sample_hdr.hdr` — 96x48 Radiance RGBE HDR sky/sun test image

Run any demo from the repository root (where `eu.cfg` sets `-i include`):

```bash
eui demo/ext/image/01_basic_resize_webp.ex
eui demo/ext/image/02_crop_rotate_paste.ex
eui demo/ext/image/03_exif_and_hdr.ex
eui demo/ext/image/04_threaded_batch.ex
```

Generated output images are saved under `demo/ext/image/out/`.

| Demo | Highlights |
| :--- | :--- |
| [`01_basic_resize_webp.ex`](01_basic_resize_webp.ex) | `img_probe`, `img_load` (auto-orient), `img_thumbnail`, `img_fit_cover`, `img_save` (WebP & PNG), and `img_make_thumbnail` |
| [`02_crop_rotate_paste.ex`](02_crop_rotate_paste.ex) | `img_crop`, `img_rotate`, `img_flip_h`, `img_paste` (Porter-Duff alpha compositing), `img_blur`, `img_grayscale`, `in_place = 0` vs `1` |
| [`03_exif_and_hdr.ex`](03_exif_and_hdr.ex) | `img_exif_file` (`{{key, val}, ...}`), `img_exif_get`, EXIF/GPS strip verification on save, and HDR ACES vs Reinhard tone mapping |
| [`04_threaded_batch.ex`](04_threaded_batch.ex) | Parallel worker pool via `std/thread.e` (`pool_create`, `pool_map`, `chan_*`, `cancel_token`) with per-thread `img_last_error()` |
