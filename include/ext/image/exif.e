--**
-- **Read-Only EXIF Metadata** (`namespace img_exif`).
--
-- Extracts safe, read-only EXIF metadata from JPEG `APP1` and WebP RIFF `EXIF`
-- containers (`II` little-endian and `MM` big-endian TIFF IFDs) into pure
-- Euphoria `{{key, val}, ...}` sequences — zero `std/map.e` handles, natively
-- safe to pass across `thread_create()`, `chan_send()`, and `shared_freeze()`.
-- Automatically re-exported by `ext/image/image.e`.

namespace img_exif

include std/dll.e
include std/machine.e
include ext/image/loader.e

function extract_exif_pairs(atom ex)
	integer count = c_func(C_EUIMG_EXIF_COUNT, {ex})
	sequence out = {}
	for i = 0 to count - 1 do
		atom kp = c_func(C_EUIMG_EXIF_KEY, {ex, i})
		sequence key = ""
		if kp != 0 then
			key = peek_string(kp)
		end if
		integer t = c_func(C_EUIMG_EXIF_TYPE, {ex, i})
		object val = ""
		if t = EUIMG_EXIF_INT then
			val = c_func(C_EUIMG_EXIF_INT, {ex, i})
		elsif t = EUIMG_EXIF_DOUBLE then
			val = c_func(C_EUIMG_EXIF_DOUBLE, {ex, i})
		elsif t = EUIMG_EXIF_STRING then
			atom sp = c_func(C_EUIMG_EXIF_STRING, {ex, i})
			if sp != 0 then
				val = peek_string(sp)
			end if
		end if
		out = append(out, {key, val})
	end for
	c_proc(C_EUIMG_EXIF_FREE, {ex})
	return out
end function

--**
-- Read EXIF metadata from an image file (JPEG `APP1` or WebP `EXIF`).
--
-- Parameters:
-- - `path`: UTF-8 file path.
--
-- Returns:
-- Sequence of `{{key, val}, ...}` pairs (`{}` when the image contains no EXIF),
-- or `-1` on I/O or invalid-path error (check `img_last_error()`).
--
-- Recognized keys: `"orientation"`, `"make"`, `"model"`, `"software"`,
-- `"datetime"`, `"iso"`, `"fnumber"`, `"exposure_time"`, `"focal_length"`,
-- `"gps_lat"`, `"gps_lon"`, `"gps_alt"`.
--
-- Example:
-- ```euphoria
-- object exif = img_exif_file("photo.jpg")
-- if sequence(exif) then
--     integer ori = img_exif_get(exif, "orientation", 1)
-- end if
-- ```
public function img_exif_file(sequence path)
	atom p = 0
	if length(path) > 0 then
		p = allocate_string(path)
	end if
	atom ex = c_func(C_EUIMG_EXIF_FILE, {p})
	if p != 0 then
		free(p)
	end if
	if ex = 0 then
		return -1
	end if
	return extract_exif_pairs(ex)
end function

--**
-- Read EXIF metadata from an in-memory encoded image byte sequence.
--
-- Parameters:
-- - `data`: raw encoded JPEG/WebP/PNG/etc. byte sequence.
--
-- Returns:
-- Sequence of `{{key, val}, ...}` pairs (`{}` when no EXIF is present),
-- or `-1` on invalid/empty input.
public function img_exif_mem(sequence data)
	integer n = length(data)
	if n = 0 then
		atom ex0 = c_func(C_EUIMG_EXIF_MEM, {0, 0})
		if ex0 = 0 then
			return -1
		end if
		return extract_exif_pairs(ex0)
	end if
	atom buf = allocate(n)
	poke(buf, data)
	atom ex = c_func(C_EUIMG_EXIF_MEM, {buf, n})
	free(buf)
	if ex = 0 then
		return -1
	end if
	return extract_exif_pairs(ex)
end function

--**
-- Look up `key` in an EXIF `{{key, val}, ...}` sequence returned by `img_exif_file()`
-- or `img_exif_mem()`.
--
-- Parameters:
-- - `exif`: EXIF sequence (or `-1` error sentinel).
-- - `key`: field name (e.g. `"orientation"`, `"make"`, `"gps_lat"`).
-- - `default_val`: fallback value returned when `exif` is an atom or `key` is absent.
--
-- Returns:
-- Associated EXIF value if found, otherwise `default_val`.
public function img_exif_get(object exif, sequence key, object default_val = 0)
	if atom(exif) then
		return default_val
	end if
	for i = 1 to length(exif) do
		object kv = exif[i]
		if sequence(kv) and length(kv) >= 2 and equal(kv[1], key) then
			return kv[2]
		end if
	end for
	return default_val
end function
