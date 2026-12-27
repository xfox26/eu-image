--**
-- **Layer 2 — Batch & Zero-Copy Pixel Access** (`namespace img_pixels`).
--
-- Provides 0-based pixel, row, rectangle, full-buffer, and raw zero-copy pointer
-- access to RGBA8 C image buffers. Automatically re-exported by `ext/image/image.e`.
--
-- All coordinates are `0`-based (`0 .. width-1`, `0 .. height-1`), and pixel
-- bytes are laid out in contiguous row-major `RGBA` order (`4` bytes per pixel).
--
-- **Thread-safety note:** do not mutate the same image handle concurrently from
-- multiple threads without external synchronization.

namespace img_pixels

include std/dll.e
include std/machine.e
include ext/image/loader.e

--**
-- Read a single RGBA pixel at 0-based coordinates `(x, y)`.
--
-- Parameters:
-- - `im`: image handle.
-- - `x`: 0-based horizontal coordinate (`0 .. width - 1`).
-- - `y`: 0-based vertical coordinate (`0 .. height - 1`).
--
-- Returns:
-- `{r, g, b, a}` sequence (`0..255`), or `-1` on invalid handle or out-of-bounds coordinates.
--
-- Example:
-- ```euphoria
-- object px = img_get_pixel(im, 0, 0)
-- if sequence(px) then
--     printf(1, "RGBA = %d,%d,%d,%d\n", px)
-- end if
-- ```
public function img_get_pixel(atom im, integer x, integer y)
	atom buf = allocate(4)
	integer ok = c_func(C_EUIMG_GET_PIXEL, {im, x, y, buf, buf + 1, buf + 2, buf + 3})
	if ok = 0 then
		free(buf)
		return -1
	end if
	sequence px = peek({buf, 4})
	free(buf)
	return px
end function

--**
-- Write a single RGBA pixel at 0-based coordinates `(x, y)`.
--
-- Parameters:
-- - `im`: image handle.
-- - `x`: 0-based horizontal coordinate (`0 .. width - 1`).
-- - `y`: 0-based vertical coordinate (`0 .. height - 1`).
-- - `rgba`: `{r, g, b}`, `{r, g, b, a}`, or packed `0xRRGGBBAA` color.
--
-- Returns:
-- `1` on success, `0` on invalid handle, out-of-bounds coordinates, or invalid color.
public function img_set_pixel(atom im, integer x, integer y, object rgba)
	object c = parse_rgba(rgba)
	if atom(c) then
		return 0
	end if
	return c_func(C_EUIMG_SET_PIXEL, {im, x, y, c[1], c[2], c[3], c[4]})
end function

--**
-- Copy an entire horizontal scanline `y` (`width * 4` RGBA bytes).
--
-- Parameters:
-- - `im`: image handle.
-- - `y`: 0-based row index (`0 .. height - 1`).
--
-- Returns:
-- Flat sequence of `width * 4` byte values (`0..255`), or `-1` on error.
public function img_get_row(atom im, integer y)
	integer w = c_func(C_EUIMG_WIDTH, {im})
	if w <= 0 then
		return -1
	end if
	atom need = w * 4
	atom buf = allocate(need)
	integer ok = c_func(C_EUIMG_GET_ROW, {im, y, buf, need})
	if ok = 0 then
		free(buf)
		return -1
	end if
	sequence row = peek({buf, need})
	free(buf)
	return row
end function

--**
-- Overwrite horizontal scanline `y` from a flat `width * 4` RGBA byte sequence.
--
-- Parameters:
-- - `im`: image handle.
-- - `y`: 0-based row index (`0 .. height - 1`).
-- - `rgba_bytes`: flat sequence of `width * 4` byte values (`0..255`).
--
-- Returns:
-- `1` on success, `0` on invalid handle, out-of-bounds `y`, or wrong byte length.
public function img_set_row(atom im, integer y, sequence rgba_bytes)
	integer n = length(rgba_bytes)
	if n = 0 then
		return c_func(C_EUIMG_SET_ROW, {im, y, 0, 0})
	end if
	atom buf = allocate(n)
	poke(buf, rgba_bytes)
	integer ok = c_func(C_EUIMG_SET_ROW, {im, y, buf, n})
	free(buf)
	return ok
end function

--**
-- Copy a rectangular sub-region `(x, y, w, h)` into a flat `w * h * 4` RGBA byte sequence.
--
-- Parameters:
-- - `im`: image handle.
-- - `x`: 0-based left edge.
-- - `y`: 0-based top edge.
-- - `w`: region width in pixels (`> 0`).
-- - `h`: region height in pixels (`> 0`).
--
-- Returns:
-- Flat sequence of `w * h * 4` bytes, or `-1` on invalid handle or out-of-bounds rectangle.
public function img_get_region(atom im, integer x, integer y, integer w, integer h)
	if im = 0 or w <= 0 or h <= 0 then
		return -1
	end if
	atom need = w * h * 4
	atom buf = allocate(need)
	integer ok = c_func(C_EUIMG_GET_REGION, {im, x, y, w, h, buf, need})
	if ok = 0 then
		free(buf)
		return -1
	end if
	sequence region = peek({buf, need})
	free(buf)
	return region
end function

--**
-- Overwrite a rectangular sub-region `(x, y, w, h)` from a flat `w * h * 4` RGBA byte sequence.
--
-- Parameters:
-- - `im`: image handle.
-- - `x`: 0-based left edge.
-- - `y`: 0-based top edge.
-- - `w`: region width in pixels (`> 0`).
-- - `h`: region height in pixels (`> 0`).
-- - `rgba_bytes`: flat sequence of at least `w * h * 4` byte values.
--
-- Returns:
-- `1` on success, `0` on invalid handle, out-of-bounds rectangle, or undersized buffer.
public function img_set_region(atom im, integer x, integer y, integer w, integer h, sequence rgba_bytes)
	integer n = length(rgba_bytes)
	if n = 0 then
		return c_func(C_EUIMG_SET_REGION, {im, x, y, w, h, 0, 0})
	end if
	atom buf = allocate(n)
	poke(buf, rgba_bytes)
	integer ok = c_func(C_EUIMG_SET_REGION, {im, x, y, w, h, buf, n})
	free(buf)
	return ok
end function

--**
-- Copy the entire image buffer into a flat RGBA8 byte sequence (`width * height * 4` bytes).
--
-- Parameters:
-- - `im`: image handle.
--
-- Returns:
-- Flat sequence of `width * height * 4` bytes, or `-1` on invalid handle.
public function img_to_bytes(atom im)
	atom need = c_func(C_EUIMG_BYTE_SIZE, {im})
	if need <= 0 then
		return -1
	end if
	atom buf = allocate(need)
	integer ok = c_func(C_EUIMG_TO_BYTES, {im, buf, need})
	if ok = 0 then
		free(buf)
		return -1
	end if
	sequence data = peek({buf, need})
	free(buf)
	return data
end function

--**
-- Overwrite the entire image buffer from a flat RGBA8 byte sequence (`width * height * 4` bytes).
--
-- Parameters:
-- - `im`: image handle.
-- - `rgba_bytes`: flat sequence of `width * height * 4` byte values.
--
-- Returns:
-- `1` on success, `0` on invalid handle or undersized buffer.
public function img_from_bytes(atom im, sequence rgba_bytes)
	integer n = length(rgba_bytes)
	if n = 0 then
		return c_func(C_EUIMG_FROM_BYTES, {im, 0, 0})
	end if
	atom buf = allocate(n)
	poke(buf, rgba_bytes)
	integer ok = c_func(C_EUIMG_FROM_BYTES, {im, buf, n})
	free(buf)
	return ok
end function

--**
-- Return the raw C pointer to the contiguous RGBA8 pixel buffer for zero-copy access.
--
-- Warning: the pointer is invalidated by `img_free(im)` or any `in_place = 1`
-- dimension-changing operation (`img_resize`, `img_crop`, `img_rotate*`, etc.).
--
-- Parameters:
-- - `im`: image handle.
--
-- Returns:
-- Memory address (`uint8_t *`), or `0` if `im` is invalid.
public function img_data_ptr(atom im)
	return c_func(C_EUIMG_DATA_PTR, {im})
end function

--**
-- Return the byte size of the contiguous RGBA8 pixel buffer (`width * height * 4`).
--
-- Parameters:
-- - `im`: image handle.
--
-- Returns:
-- Byte size (`atom`), or `0` if `im` is invalid.
public function img_byte_size(atom im)
	return c_func(C_EUIMG_BYTE_SIZE, {im})
end function

--**
-- Fill a 0-based rectangle `(x, y, w, h)` directly in the image buffer with a solid RGBA color.
--
-- Parameters:
-- - `im`: image handle.
-- - `x`: 0-based left edge.
-- - `y`: 0-based top edge.
-- - `w`: rectangle width (`> 0`).
-- - `h`: rectangle height (`> 0`).
-- - `rgba`: `{r, g, b}`, `{r, g, b, a}`, or packed `0xRRGGBBAA` color.
--
-- Returns:
-- `1` on success, `0` on invalid handle, out-of-bounds rectangle, or invalid color.
public function img_fill_rect(atom im, integer x, integer y, integer w, integer h, object rgba)
	object c = parse_rgba(rgba)
	if atom(c) then
		return 0
	end if
	return c_func(C_EUIMG_FILL_RECT, {im, x, y, w, h, c[1], c[2], c[3], c[4]})
end function
