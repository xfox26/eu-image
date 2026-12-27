--**
-- **eu-image — Official Image Processing Extension for Threaded Euphoria** (`namespace img`).
--
-- Self-contained RGBA8 image processing built on vendored `stb` (`stb_image`,
-- `stb_image_write`, `stb_image_resize2`), Google `libwebp v1.6.0`, and a pure-C99
-- read-only EXIF parser. Automatically re-exports `ext/image/pixels.e` and
-- `ext/image/exif.e`.
--
-- Key conventions:
-- - **0-based coordinates** (`0 .. width-1`, `0 .. height-1`) everywhere.
-- - **`in_place = 1` default:** transform routines accept optional `integer in_place = 1`
--   as their last parameter and return an `atom` (`handle` on success — the same `im`
--   when `in_place = 1`, a new handle when `in_place = 0` — or `0` on error with the
--   original `im` left untouched).
-- - **Decompression bomb protection:** `16384 x 16384` default dimension cap
--   (configurable via `img_set_max_dimensions()`).
-- - **Privacy-safe saving:** saving strips EXIF/GPS metadata automatically.
--
-- Quick Start:
-- ```euphoria
-- include ext/image/image.e
--
-- atom im = img_load("photo.jpg")
-- img_thumbnail(im, 800, 800)
-- img_save(im, "thumb.webp", 85)
-- img_free(im)
-- ```

namespace img

include std/dll.e
include std/machine.e
include ext/image/loader.e
public include ext/image/pixels.e
public include ext/image/exif.e

public constant
	-- Infer output image format from file extension (`img_save` / `img_convert` / `img_make_thumbnail`).
	IMG_FMT_AUTO          = 0,
	-- Lossless PNG format.
	IMG_FMT_PNG           = 1,
	-- Lossy JPEG format (strips alpha and EXIF/GPS metadata).
	IMG_FMT_JPEG          = 2,
	-- Lossy WebP format.
	IMG_FMT_WEBP          = 3,
	-- Lossless WebP format.
	IMG_FMT_WEBP_LOSSLESS = 4,
	-- Uncompressed Windows BMP format.
	IMG_FMT_BMP           = 5,
	-- Uncompressed Truevision TGA format.
	IMG_FMT_TGA           = 6

public constant
	-- ACES filmic tone mapping operator for Radiance HDR (default).
	IMG_TONEMAP_ACES      = 1,
	-- Reinhard global tone mapping operator for Radiance HDR.
	IMG_TONEMAP_REINHARD  = 2

-- ---- Diagnostics & global configuration ----

--**
-- Return the `eu-image` native library version string.
--
-- Returns:
-- UTF-8 version string (e.g. `"0.1.0"`).
public function img_version()
	atom p = c_func(C_EUIMG_VERSION, {})
	if p = 0 then
		return ""
	end if
	return peek_string(p)
end function

--**
-- Return the most recent error message recorded on the calling OS thread.
--
-- Returns:
-- UTF-8 error message, or `""` when the last call succeeded.
public function img_last_error()
	atom p = c_func(C_EUIMG_LAST_ERROR, {})
	if p = 0 then
		return ""
	end if
	return peek_string(p)
end function

--**
-- Clear the calling OS thread's last error message.
public procedure img_clear_error()
	c_proc(C_EUIMG_CLEAR_ERROR, {})
end procedure

--**
-- Set the global maximum allowed image dimensions (decompression bomb protection).
-- Thread-safe (atomic). Default is `16384 x 16384`.
--
-- Parameters:
-- - `max_w`: maximum width in pixels (`> 0`).
-- - `max_h`: maximum height in pixels (`> 0`).
--
-- Returns:
-- `1` on success, `0` if `max_w <= 0` or `max_h <= 0`.
public function img_set_max_dimensions(integer max_w, integer max_h)
	return c_func(C_EUIMG_SET_MAX_DIMS, {max_w, max_h})
end function

--**
-- Query the current global maximum allowed image dimensions. Thread-safe.
--
-- Returns:
-- `{max_w, max_h}` integer sequence.
public function img_get_max_dimensions()
	atom buf = allocate(8)
	c_proc(C_EUIMG_GET_MAX_DIMS, {buf, buf + 4})
	sequence dims = {peek4s(buf), peek4s(buf + 4)}
	free(buf)
	return dims
end function

-- ---- Lifecycle, loading, probing & saving ----

--**
-- Create a new `width x height` RGBA8 image filled with `fill_rgba`.
--
-- Parameters:
-- - `width`: image width (`> 0`).
-- - `height`: image height (`> 0`).
-- - `fill_rgba`: initial color as `{r, g, b}`, `{r, g, b, a}`, or packed `0xRRGGBBAA` (default `{0, 0, 0, 0}`).
--
-- Returns:
-- Non-zero image handle, or `0` on error (check `img_last_error()`).
public function img_create(integer width, integer height, object fill_rgba = {0, 0, 0, 0})
	object c = parse_rgba(fill_rgba)
	if atom(c) then
		return 0
	end if
	return c_func(C_EUIMG_CREATE, {width, height, c[1], c[2], c[3], c[4]})
end function

--**
-- Create an independent deep copy of an existing image handle.
--
-- Parameters:
-- - `im`: source image handle.
--
-- Returns:
-- New image handle, or `0` on error.
public function img_clone(atom im)
	return c_func(C_EUIMG_CLONE, {im})
end function

--**
-- Load an image file (PNG, JPEG, WebP, BMP, TGA, or GIF) into an RGBA8 buffer.
--
-- Parameters:
-- - `path`: UTF-8 file path.
-- - `auto_orient`: when non-zero (default `1`), applies EXIF orientation (`1..8`) automatically.
--
-- Returns:
-- Non-zero image handle, or `0` on error (check `img_last_error()`).
public function img_load(sequence path, integer auto_orient = 1)
	if length(path) = 0 then
		return c_func(C_EUIMG_LOAD, {0, auto_orient})
	end if
	atom p = allocate_string(path)
	atom im = c_func(C_EUIMG_LOAD, {p, auto_orient})
	free(p)
	return im
end function

--**
-- Decode an image from an in-memory byte sequence (PNG, JPEG, WebP, BMP, TGA, or GIF).
--
-- Parameters:
-- - `data`: encoded image bytes.
-- - `auto_orient`: when non-zero (default `1`), applies EXIF orientation (`1..8`) automatically.
--
-- Returns:
-- Non-zero image handle, or `0` on error.
public function img_load_mem(sequence data, integer auto_orient = 1)
	integer n = length(data)
	if n = 0 then
		return c_func(C_EUIMG_LOAD_MEM, {0, 0, auto_orient})
	end if
	atom buf = allocate(n)
	poke(buf, data)
	atom im = c_func(C_EUIMG_LOAD_MEM, {buf, n, auto_orient})
	free(buf)
	return im
end function

--**
-- Load a Radiance HDR (`.hdr`) file with tone mapping and linear-to-sRGB conversion.
--
-- Parameters:
-- - `path`: UTF-8 `.hdr` file path.
-- - `exposure`: positive finite linear exposure multiplier (default `1.0`).
-- - `tonemap_op`: `IMG_TONEMAP_ACES` (default `1`) or `IMG_TONEMAP_REINHARD` (`2`).
--
-- Returns:
-- Non-zero RGBA8 image handle, or `0` on error.
public function img_load_hdr(sequence path, atom exposure = 1.0, integer tonemap_op = IMG_TONEMAP_ACES)
	if length(path) = 0 then
		return c_func(C_EUIMG_LOAD_HDR, {0, exposure, tonemap_op})
	end if
	atom p = allocate_string(path)
	atom im = c_func(C_EUIMG_LOAD_HDR, {p, exposure, tonemap_op})
	free(p)
	return im
end function

--**
-- Decode a Radiance HDR (`.hdr`) byte sequence with tone mapping and linear-to-sRGB conversion.
--
-- Parameters:
-- - `data`: raw `.hdr` file bytes.
-- - `exposure`: positive finite linear exposure multiplier (default `1.0`).
-- - `tonemap_op`: `IMG_TONEMAP_ACES` (default `1`) or `IMG_TONEMAP_REINHARD` (`2`).
--
-- Returns:
-- Non-zero RGBA8 image handle, or `0` on error.
public function img_load_hdr_mem(sequence data, atom exposure = 1.0, integer tonemap_op = IMG_TONEMAP_ACES)
	integer n = length(data)
	if n = 0 then
		return c_func(C_EUIMG_LOAD_HDR_MEM, {0, 0, exposure, tonemap_op})
	end if
	atom buf = allocate(n)
	poke(buf, data)
	atom im = c_func(C_EUIMG_LOAD_HDR_MEM, {buf, n, exposure, tonemap_op})
	free(buf)
	return im
end function

--**
-- Inspect image metadata from disk without decoding pixel data.
--
-- Parameters:
-- - `path`: UTF-8 file path.
--
-- Returns:
-- `{width, height, channels, is_hdr}` sequence on success, or `-1` on error.
public function img_probe(sequence path)
	atom buf = allocate(16)
	atom p = 0
	if length(path) > 0 then
		p = allocate_string(path)
	end if
	integer ok = c_func(C_EUIMG_PROBE, {p, buf, buf + 4, buf + 8, buf + 12})
	if p != 0 then
		free(p)
	end if
	if ok = 0 then
		free(buf)
		return -1
	end if
	sequence res = {peek4s(buf), peek4s(buf + 4), peek4s(buf + 8), peek4s(buf + 12)}
	free(buf)
	return res
end function

--**
-- Inspect image metadata from memory without decoding pixel data.
--
-- Parameters:
-- - `data`: encoded image byte sequence.
--
-- Returns:
-- `{width, height, channels, is_hdr}` sequence on success, or `-1` on error.
public function img_probe_mem(sequence data)
	integer n = length(data)
	atom out = allocate(16)
	atom buf = 0
	if n > 0 then
		buf = allocate(n)
		poke(buf, data)
	end if
	integer ok = c_func(C_EUIMG_PROBE_MEM, {buf, n, out, out + 4, out + 8, out + 12})
	if buf != 0 then
		free(buf)
	end if
	if ok = 0 then
		free(out)
		return -1
	end if
	sequence res = {peek4s(out), peek4s(out + 4), peek4s(out + 8), peek4s(out + 12)}
	free(out)
	return res
end function

--**
-- Return the width of an image in pixels (`0` if invalid handle).
--
-- Parameters:
-- - `im`: image handle.
--
-- Returns:
-- Integer pixel width.
public function img_width(atom im)
	return c_func(C_EUIMG_WIDTH, {im})
end function

--**
-- Return the height of an image in pixels (`0` if invalid handle).
--
-- Parameters:
-- - `im`: image handle.
--
-- Returns:
-- Integer pixel height.
public function img_height(atom im)
	return c_func(C_EUIMG_HEIGHT, {im})
end function

--**
-- Return `{width, height}` of an open image handle.
--
-- Parameters:
-- - `im`: image handle.
--
-- Returns:
-- `{width, height}` sequence, or `-1` if `im` is invalid (`0`).
public function img_info(atom im)
	integer w = c_func(C_EUIMG_WIDTH, {im})
	integer h = c_func(C_EUIMG_HEIGHT, {im})
	if w <= 0 or h <= 0 then
		return -1
	end if
	return {w, h}
end function

--**
-- Free an image handle (`0`-safe).
--
-- Parameters:
-- - `im`: image handle to release.
public procedure img_free(atom im)
	c_proc(C_EUIMG_FREE, {im})
end procedure

--**
-- Encode and save an image to disk. Strips EXIF/GPS metadata automatically.
--
-- Parameters:
-- - `im`: image handle.
-- - `path`: destination UTF-8 file path.
-- - `quality`: `1..100` for JPEG/WebP, or `0` for format default (`90` JPEG, `85` WebP).
-- - `fmt`: `IMG_FMT_AUTO` (default, inferred from extension) or concrete `IMG_FMT_*`.
--
-- Returns:
-- `1` on success, `0` on error (check `img_last_error()`).
public function img_save(atom im, sequence path, integer quality = 0, integer fmt = IMG_FMT_AUTO)
	if length(path) = 0 then
		return c_func(C_EUIMG_SAVE, {im, 0, fmt, quality})
	end if
	atom p = allocate_string(path)
	integer ok = c_func(C_EUIMG_SAVE, {im, p, fmt, quality})
	free(p)
	return ok
end function

--**
-- Encode an image into a byte sequence in memory. Strips EXIF/GPS metadata automatically.
--
-- Parameters:
-- - `im`: image handle.
-- - `fmt`: concrete `IMG_FMT_*` (`IMG_FMT_PNG` default; `IMG_FMT_AUTO` is invalid here).
-- - `quality`: `1..100` for JPEG/WebP, or `0` for format default.
--
-- Returns:
-- Encoded byte sequence on success, or `-1` on error.
public function img_save_mem(atom im, integer fmt = IMG_FMT_PNG, integer quality = 0)
	atom out = allocate(EU_PTR_BYTES + EU_SIZE_T_BYTES)
	atom ptr_slot = out
	atom len_slot = out + EU_PTR_BYTES
	integer ok = c_func(C_EUIMG_SAVE_MEM, {im, fmt, quality, ptr_slot, len_slot})
	if ok = 0 then
		free(out)
		return -1
	end if
	atom data_ptr = peek_ptr(ptr_slot)
	atom data_len = peek_size_t(len_slot)
	free(out)
	if data_ptr = 0 or data_len <= 0 then
		if data_ptr != 0 then
			c_proc(C_EUIMG_FREE_MEM, {data_ptr})
		end if
		return -1
	end if
	sequence bytes = peek({data_ptr, data_len})
	c_proc(C_EUIMG_FREE_MEM, {data_ptr})
	return bytes
end function

-- ---- Geometry & filters (in_place = 1 default, returning atom) ----

--**
-- Crop an image to the 0-based rectangle `(x, y, w, h)`.
--
-- Parameters:
-- - `im`: image handle.
-- - `x`: 0-based left edge.
-- - `y`: 0-based top edge.
-- - `w`: crop width (`> 0`).
-- - `h`: crop height (`> 0`).
-- - `in_place`: `1` (default) mutates `im` and returns `im`; `0` returns a new handle.
--
-- Returns:
-- Image handle on success, or `0` on error (leaving original `im` intact).
public function img_crop(atom im, integer x, integer y, integer w, integer h, integer in_place = 1)
	return c_func(C_EUIMG_CROP, {im, x, y, w, h, in_place})
end function

--**
-- Resize an image using sRGB-aware high-quality resampling (`stb_image_resize2`).
--
-- Parameters:
-- - `im`: image handle.
-- - `new_w`: target width (`> 0`).
-- - `new_h`: target height (`> 0`).
-- - `in_place`: `1` (default) mutates `im`; `0` returns a new handle.
--
-- Returns:
-- Image handle on success, or `0` on error (leaving original `im` intact).
public function img_resize(atom im, integer new_w, integer new_h, integer in_place = 1)
	return c_func(C_EUIMG_RESIZE, {im, new_w, new_h, in_place})
end function

--**
-- Shrink an image proportionally to fit inside `max_w x max_h` (never upscales).
--
-- Parameters:
-- - `im`: image handle.
-- - `max_w`: maximum bounding width (`> 0`).
-- - `max_h`: maximum bounding height (`> 0`).
-- - `in_place`: `1` (default) mutates `im`; `0` returns a new handle.
--
-- Returns:
-- Image handle on success, or `0` on error.
public function img_thumbnail(atom im, integer max_w, integer max_h, integer in_place = 1)
	return c_func(C_EUIMG_THUMBNAIL, {im, max_w, max_h, in_place})
end function

--**
-- Scale proportionally and center-crop so the image exactly covers `target_w x target_h`.
--
-- Parameters:
-- - `im`: image handle.
-- - `target_w`: exact output width (`> 0`).
-- - `target_h`: exact output height (`> 0`).
-- - `in_place`: `1` (default) mutates `im`; `0` returns a new handle.
--
-- Returns:
-- Image handle on success, or `0` on error.
public function img_fit_cover(atom im, integer target_w, integer target_h, integer in_place = 1)
	return c_func(C_EUIMG_FIT_COVER, {im, target_w, target_h, in_place})
end function

--**
-- Rotate an image 90 degrees clockwise.
--
-- Parameters:
-- - `im`: image handle.
-- - `in_place`: `1` (default) mutates `im`; `0` returns a new handle.
--
-- Returns:
-- Image handle on success, or `0` on error.
public function img_rotate_90(atom im, integer in_place = 1)
	return c_func(C_EUIMG_ROTATE_90, {im, in_place})
end function

--**
-- Rotate an image 180 degrees.
--
-- Parameters:
-- - `im`: image handle.
-- - `in_place`: `1` (default) mutates `im`; `0` returns a new handle.
--
-- Returns:
-- Image handle on success, or `0` on error.
public function img_rotate_180(atom im, integer in_place = 1)
	return c_func(C_EUIMG_ROTATE_180, {im, in_place})
end function

--**
-- Rotate an image 270 degrees clockwise (90 degrees counter-clockwise).
--
-- Parameters:
-- - `im`: image handle.
-- - `in_place`: `1` (default) mutates `im`; `0` returns a new handle.
--
-- Returns:
-- Image handle on success, or `0` on error.
public function img_rotate_270(atom im, integer in_place = 1)
	return c_func(C_EUIMG_ROTATE_270, {im, in_place})
end function

--**
-- Rotate an image clockwise by an arbitrary angle using bilinear interpolation.
-- Expands the output canvas to fit the rotated bounding box.
--
-- Parameters:
-- - `im`: image handle.
-- - `angle_deg`: clockwise rotation angle in degrees.
-- - `bg_rgba`: background fill color `{r, g, b}`, `{r, g, b, a}`, or `0xRRGGBBAA` (default `{0, 0, 0, 0}`).
-- - `in_place`: `1` (default) mutates `im`; `0` returns a new handle.
--
-- Returns:
-- Image handle on success, or `0` on error.
public function img_rotate(atom im, atom angle_deg, object bg_rgba = {0, 0, 0, 0}, integer in_place = 1)
	object c = parse_rgba(bg_rgba)
	if atom(c) then
		return 0
	end if
	return c_func(C_EUIMG_ROTATE, {im, angle_deg, c[1], c[2], c[3], c[4], in_place})
end function

--**
-- Flip an image horizontally (mirror left-to-right).
--
-- Parameters:
-- - `im`: image handle.
-- - `in_place`: `1` (default) mutates `im`; `0` returns a new handle.
--
-- Returns:
-- Image handle on success, or `0` on error.
public function img_flip_h(atom im, integer in_place = 1)
	return c_func(C_EUIMG_FLIP_H, {im, in_place})
end function

--**
-- Flip an image vertically (mirror top-to-bottom).
--
-- Parameters:
-- - `im`: image handle.
-- - `in_place`: `1` (default) mutates `im`; `0` returns a new handle.
--
-- Returns:
-- Image handle on success, or `0` on error.
public function img_flip_v(atom im, integer in_place = 1)
	return c_func(C_EUIMG_FLIP_V, {im, in_place})
end function

--**
-- Composite `src` onto `dst` at `(dst_x, dst_y)` using Porter-Duff `source-over` blending.
-- Clips cleanly when `src` extends outside `dst`.
--
-- Parameters:
-- - `dst`: destination image handle.
-- - `src`: source image handle (may equal `dst`).
-- - `dst_x`: 0-based destination X offset (default `0`).
-- - `dst_y`: 0-based destination Y offset (default `0`).
-- - `opacity`: opacity multiplier in `0.0 .. 1.0` (default `1.0`).
-- - `in_place`: `1` (default) mutates `dst`; `0` returns a new handle.
--
-- Returns:
-- Image handle on success, or `0` on error.
public function img_paste(atom dst, atom src, integer dst_x = 0, integer dst_y = 0, atom opacity = 1.0, integer in_place = 1)
	return c_func(C_EUIMG_PASTE, {dst, src, dst_x, dst_y, opacity, in_place})
end function

--**
-- Convert an image to Rec.709 grayscale (`0.2126*R + 0.7152*G + 0.0722*B`), preserving alpha.
--
-- Parameters:
-- - `im`: image handle.
-- - `in_place`: `1` (default) mutates `im`; `0` returns a new handle.
--
-- Returns:
-- Image handle on success, or `0` on error.
public function img_grayscale(atom im, integer in_place = 1)
	return c_func(C_EUIMG_GRAYSCALE, {im, in_place})
end function

--**
-- Apply a fast separable 3-pass alpha-premultiplied blur approximating Gaussian blur.
--
-- Parameters:
-- - `im`: image handle.
-- - `radius`: non-negative finite blur radius (default `2.0`).
-- - `in_place`: `1` (default) mutates `im`; `0` returns a new handle.
--
-- Returns:
-- Image handle on success, or `0` on error.
public function img_blur(atom im, atom radius = 2.0, integer in_place = 1)
	return c_func(C_EUIMG_BLUR, {im, radius, in_place})
end function

--**
-- Adjust image brightness (`-1.0 .. 1.0`) and contrast (`>= -1.0`), preserving alpha.
--
-- Parameters:
-- - `im`: image handle.
-- - `brightness`: additive brightness shift (`0.0` = unchanged).
-- - `contrast`: contrast adjustment (`0.0` = unchanged, `-1.0` = flat mid-gray).
-- - `in_place`: `1` (default) mutates `im`; `0` returns a new handle.
--
-- Returns:
-- Image handle on success, or `0` on error.
public function img_brightness_contrast(atom im, atom brightness = 0.0, atom contrast = 0.0, integer in_place = 1)
	return c_func(C_EUIMG_BRIGHTNESS_CONTRAST, {im, brightness, contrast, in_place})
end function

-- ---- Layer 1 one-line convenience helpers ----

--**
-- Convert an image file from `src_path` to `dst_path` in one call.
-- Automatically applies EXIF orientation and strips EXIF/GPS metadata on save.
--
-- Parameters:
-- - `src_path`: source UTF-8 image file path.
-- - `dst_path`: destination UTF-8 image file path.
-- - `quality`: `1..100` for JPEG/WebP, or `0` for format default.
-- - `fmt`: `IMG_FMT_AUTO` (default) or concrete `IMG_FMT_*`.
-- - `auto_orient`: non-zero (default `1`) to apply EXIF orientation.
--
-- Returns:
-- `1` on success, `0` on error (check `img_last_error()`).
public function img_convert(sequence src_path, sequence dst_path, integer quality = 0, integer fmt = IMG_FMT_AUTO, integer auto_orient = 1)
	atom im = img_load(src_path, auto_orient)
	if im = 0 then
		return 0
	end if
	integer ok = img_save(im, dst_path, quality, fmt)
	img_free(im)
	return ok
end function

--**
-- Load `src_path`, shrink proportionally to fit within `max_w x max_h`, and save to `dst_path` in one call.
--
-- Parameters:
-- - `src_path`: source UTF-8 image file path.
-- - `dst_path`: destination UTF-8 image file path.
-- - `max_w`: maximum thumbnail width (`> 0`).
-- - `max_h`: maximum thumbnail height (`> 0`).
-- - `quality`: `1..100` for JPEG/WebP (default `85`).
-- - `fmt`: `IMG_FMT_AUTO` (default) or concrete `IMG_FMT_*`.
--
-- Returns:
-- `1` on success, `0` on error (check `img_last_error()`).
public function img_make_thumbnail(sequence src_path, sequence dst_path, integer max_w, integer max_h, integer quality = 85, integer fmt = IMG_FMT_AUTO)
	atom im = img_load(src_path, 1)
	if im = 0 then
		return 0
	end if
	if img_thumbnail(im, max_w, max_h, 1) = 0 then
		img_free(im)
		return 0
	end if
	integer ok = img_save(im, dst_path, quality, fmt)
	img_free(im)
	return ok
end function
