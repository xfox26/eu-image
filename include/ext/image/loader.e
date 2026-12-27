--**
-- **Low-Level FFI Loader & C Bindings** (`namespace euimage_loader`).
--
-- Handles zero-config native library discovery (`<eu_root>/lib/`, `$EUDIR/lib/`, `./lib/`,
-- OS fallback — never calls `SetDllDirectoryW`), captures `dlerror()` diagnostics on Unix,
-- defines portable cross-architecture C types (`EU_C_PTR`, `EU_C_SIZE_T`), and binds all
-- 53 flat `euimg_*` C shim functions (`C_EUIMG_*`).
--
-- Most applications should `include ext/image/image.e` instead of importing this module directly.

namespace euimage_loader

include std/dll.e
include std/filesys.e
include std/machine.e
include std/os.e

-- Portable exact-width C pointer and `size_t` types across all 6 target
-- architectures and Euphoria 4.1 / 4.2 `std/dll.e` versions (see EINS-011).
ifdef BITS64 then
	public constant
		-- Pointer-width unsigned integer FFI type (`C_POINTER`; 64-bit on `BITS64`, 32-bit on `BITS32`).
		EU_C_PTR = C_POINTER,
		-- Exact 64-bit unsigned `size_t` (`std/dll.e`'s `C_SIZE_T` is 32-bit on Windows x64).
		EU_C_SIZE_T = C_POINTER,
		-- Byte width of a C pointer (`8` on `BITS64`, `4` on `BITS32`).
		EU_PTR_BYTES = 8,
		-- Byte width of `size_t` (`8` on `BITS64`, `4` on `BITS32`).
		EU_SIZE_T_BYTES = 8
elsedef
	public constant
		-- Pointer-width unsigned integer FFI type (`C_UINT` on 32-bit targets).
		EU_C_PTR = C_UINT,
		-- Exact 32-bit unsigned `size_t`.
		EU_C_SIZE_T = C_UINT,
		-- Byte width of a C pointer (`4` on `BITS32`).
		EU_PTR_BYTES = 4,
		-- Byte width of `size_t` (`4` on `BITS32`).
		EU_SIZE_T_BYTES = 4
end ifdef

public constant
	-- EXIF entry value type: signed 32-bit integer.
	EUIMG_EXIF_INT    = 1,
	-- EXIF entry value type: IEEE-754 double-precision float.
	EUIMG_EXIF_DOUBLE = 2,
	-- EXIF entry value type: UTF-8 string.
	EUIMG_EXIF_STRING = 3

sequence g_last_load_error = ""
integer  g_dlerr_inited = 0
integer  g_c_dlerror = -1

procedure init_dlerror()
	if g_dlerr_inited then
		return
	end if
	g_dlerr_inited = 1
	ifdef UNIX then
		atom dl_lib = open_dll("libc.so.6")
		if dl_lib != 0 then
			g_c_dlerror = define_c_func(dl_lib, "dlerror", {}, C_POINTER)
		end if
		if g_c_dlerror = -1 then
			dl_lib = open_dll("libdl.so.2")
			if dl_lib != 0 then
				g_c_dlerror = define_c_func(dl_lib, "dlerror", {}, C_POINTER)
			end if
		end if
	end ifdef
end procedure

function last_dl_error()
	ifdef UNIX then
		if g_c_dlerror != -1 then
			atom p = c_func(g_c_dlerror, {})
			if p != 0 then
				return peek_string(p)
			end if
		end if
	end ifdef
	return ""
end function

function parent_dir(sequence path)
	integer n = length(path)
	while n > 0 and path[n] != '/' and path[n] != '\\' do
		n -= 1
	end while
	if n <= 1 then
		return ""
	end if
	return path[1 .. n - 1]
end function

function exe_eu_root()
	sequence cmd = command_line()
	if length(cmd) < 1 or length(cmd[1]) = 0 then
		return ""
	end if
	sequence bin_dir = parent_dir(cmd[1])
	if length(bin_dir) = 0 then
		return ""
	end if
	return parent_dir(bin_dir)
end function

function join_lib_path(sequence base, sequence lib_name)
	if length(base) = 0 then
		return lib_name
	end if
	if base[$] = '/' or base[$] = '\\' then
		return base & "lib" & SLASH & lib_name
	end if
	return base & SLASH & "lib" & SLASH & lib_name
end function

--**
-- Return the most recent `open_dll()` / `dlerror()` diagnostic captured by `load_ext_library()`.
--
-- Returns:
-- Diagnostic string, or `""` if no failure occurred.
public function last_load_error()
	return g_last_load_error
end function

--**
-- Locate and open a shared library using the canonical zero-config Bundle search order
-- (`<eu_root>/lib/`, `$EUDIR/lib/`, `./lib/`, then OS standard loader fallback).
-- Never calls `SetDllDirectoryW` (thread-safe).
--
-- Parameters:
-- - `candidates`: sequence of candidate library filenames.
-- - `display_name`: human-readable package label for diagnostics.
--
-- Returns:
-- Non-zero shared library handle from `open_dll()`, or `0` if loading failed.
public function load_ext_library(sequence candidates, sequence display_name)
	sequence roots = {}
	sequence eu_root = exe_eu_root()
	object env_eudir = getenv("EUDIR")
	g_last_load_error = ""
	init_dlerror()

	if length(eu_root) > 0 then
		roots = append(roots, eu_root)
	end if
	if atom(env_eudir) = 0 and length(env_eudir) > 0 then
		roots = append(roots, env_eudir)
	end if
	roots = append(roots, ".")

	-- 1) Explicit <root>/lib/<candidate> paths
	for r = 1 to length(roots) do
		for i = 1 to length(candidates) do
			sequence full_path = join_lib_path(roots[r], candidates[i])
			if file_exists(full_path) then
				atom lib = open_dll(full_path)
				if lib != 0 then
					return lib
				end if
				sequence err = last_dl_error()
				if length(err) > 0 then
					g_last_load_error = err
				else
					g_last_load_error = full_path & ": open_dll() failed"
				end if
			end if
		end for
	end for

	-- 2) OS standard loader fallback
	for i = 1 to length(candidates) do
		atom lib = open_dll(candidates[i])
		if lib != 0 then
			return lib
		end if
	end for

	if length(g_last_load_error) = 0 then
		g_last_load_error = display_name & ": shared library not found"
	end if
	return 0
end function

--**
-- Apply the `'+'` `cdecl` symbol prefix automatically on Windows 32-bit builds (`[EINS-002]`).
--
-- Parameters:
-- - `name`: bare C export symbol name (e.g. `"euimg_load"`).
--
-- Returns:
-- `"+" & name` on Windows 32-bit, or `name` unchanged on all other platforms.
public function c_sym(sequence name)
	ifdef WINDOWS then
		ifdef BITS32 then
			return "+" & name
		end ifdef
	end ifdef
	return name
end function

--**
-- Cached native shared-library handle returned by `open_dll()` (`libeuimage.so` / `euimage.dll`).
-- Populated lazily on first call to `get_euimage_dll()`.
public atom euimage_dll = 0

--**
-- Lazily load and return the native `eu-image` shared library handle.
-- Aborts with an error message on `stderr` if the library cannot be loaded.
--
-- Returns:
-- Non-zero shared library handle (`libeuimage.so` on Linux, `euimage.dll` on Windows).
public function get_euimage_dll()
	if euimage_dll != 0 then
		return euimage_dll
	end if
	sequence candidates
	ifdef WINDOWS then
		candidates = {"euimage.dll"}
	elsedef
		candidates = {"libeuimage.so", "libeuimage.so.0"}
	end ifdef
	euimage_dll = load_ext_library(candidates, "eu-image")
	if euimage_dll = 0 then
		puts(2, "ERROR [eu-image]: could not load shared library (" & g_last_load_error & ").\n")
		abort(1)
	end if
	return euimage_dll
end function

--**
-- Bind a C function exported by `euimage` using portable `cdecl` naming.
--
-- Parameters:
-- - `name`: C export symbol name (without `'+'` prefix).
-- - `args`: sequence of `std/dll.e` parameter type constants.
-- - `ret`: `std/dll.e` return type constant.
--
-- Returns:
-- Integer C routine ID suitable for `c_func()`.
public function euimage_bind_func(sequence name, sequence args, atom ret)
	atom lib = get_euimage_dll()
	return define_c_func(lib, c_sym(name), args, ret)
end function

--**
-- Bind a C procedure (`void` function) exported by `euimage` using portable `cdecl` naming.
--
-- Parameters:
-- - `name`: C export symbol name (without `'+'` prefix).
-- - `args`: sequence of `std/dll.e` parameter type constants.
--
-- Returns:
-- Integer C routine ID suitable for `c_proc()`.
public function euimage_bind_proc(sequence name, sequence args)
	atom lib = get_euimage_dll()
	return define_c_proc(lib, c_sym(name), args)
end function

--**
-- Read a pointer-sized unsigned value from memory address `addr` (`8` bytes on 64-bit, `4` bytes on 32-bit).
--
-- Parameters:
-- - `addr`: native memory address holding a C pointer.
--
-- Returns:
-- Unsigned pointer value (`atom`).
public function peek_ptr(atom addr)
	ifdef BITS64 then
		return peek8u(addr)
	elsedef
		return peek4u(addr)
	end ifdef
end function

--**
-- Read a `size_t` unsigned value from memory address `addr` (`8` bytes on 64-bit, `4` bytes on 32-bit).
--
-- Parameters:
-- - `addr`: native memory address holding a C `size_t`.
--
-- Returns:
-- Unsigned size value (`atom`).
public function peek_size_t(atom addr)
	ifdef BITS64 then
		return peek8u(addr)
	elsedef
		return peek4u(addr)
	end ifdef
end function

--**
-- Normalize a color argument (`{r, g, b}`, `{r, g, b, a}`, or packed `0xRRGGBBAA`) into `{r, g, b, a}`.
--
-- Parameters:
-- - `rgba`: 3- or 4-element `0..255` sequence, or packed 32-bit `0xRRGGBBAA` atom.
--
-- Returns:
-- Normalized `{r, g, b, a}` sequence on success, or `-1` if `rgba` is invalid.
public function parse_rgba(object rgba)
	if sequence(rgba) then
		integer n = length(rgba)
		if n != 3 and n != 4 then
			return -1
		end if
		sequence out = {0, 0, 0, 255}
		for i = 1 to n do
			object v = rgba[i]
			if not atom(v) or v < 0 or v > 255 then
				return -1
			end if
			out[i] = floor(v)
		end for
		return out
	elsif atom(rgba) then
		if rgba < 0 or rgba > #FFFFFFFF then
			return -1
		end if
		integer r = and_bits(floor(rgba / #1000000), #FF)
		integer g = and_bits(floor(rgba / #10000), #FF)
		integer b = and_bits(floor(rgba / #100), #FF)
		integer a = and_bits(floor(rgba), #FF)
		return {r, g, b, a}
	end if
	return -1
end function

public constant
	-- C binding: `const char *euimg_version(void)`.
	C_EUIMG_VERSION             = euimage_bind_func("euimg_version", {}, C_POINTER),
	-- C binding: `const char *euimg_last_error(void)`.
	C_EUIMG_LAST_ERROR          = euimage_bind_func("euimg_last_error", {}, C_POINTER),
	-- C binding: `void euimg_clear_error(void)`.
	C_EUIMG_CLEAR_ERROR         = euimage_bind_proc("euimg_clear_error", {}),
	-- C binding: `int euimg_set_max_dimensions(int max_w, int max_h)`.
	C_EUIMG_SET_MAX_DIMS        = euimage_bind_func("euimg_set_max_dimensions", {C_INT, C_INT}, C_INT),
	-- C binding: `void euimg_get_max_dimensions(int *out_w, int *out_h)`.
	C_EUIMG_GET_MAX_DIMS        = euimage_bind_proc("euimg_get_max_dimensions", {C_POINTER, C_POINTER}),

	-- C binding: `euimg_image_t *euimg_create(int w, int h, uint8_t r, uint8_t g, uint8_t b, uint8_t a)`.
	C_EUIMG_CREATE              = euimage_bind_func("euimg_create", {C_INT, C_INT, C_UCHAR, C_UCHAR, C_UCHAR, C_UCHAR}, EU_C_PTR),
	-- C binding: `euimg_image_t *euimg_clone(const euimg_image_t *img)`.
	C_EUIMG_CLONE               = euimage_bind_func("euimg_clone", {EU_C_PTR}, EU_C_PTR),
	-- C binding: `euimg_image_t *euimg_load(const char *path, int auto_orient)`.
	C_EUIMG_LOAD                = euimage_bind_func("euimg_load", {C_POINTER, C_INT}, EU_C_PTR),
	-- C binding: `euimg_image_t *euimg_load_mem(const uint8_t *data, size_t len, int auto_orient)`.
	C_EUIMG_LOAD_MEM            = euimage_bind_func("euimg_load_mem", {C_POINTER, EU_C_SIZE_T, C_INT}, EU_C_PTR),
	-- C binding: `euimg_image_t *euimg_load_hdr(const char *path, float exposure, int tonemap_op)`.
	C_EUIMG_LOAD_HDR            = euimage_bind_func("euimg_load_hdr", {C_POINTER, C_FLOAT, C_INT}, EU_C_PTR),
	-- C binding: `euimg_image_t *euimg_load_hdr_mem(const uint8_t *data, size_t len, float exposure, int tonemap_op)`.
	C_EUIMG_LOAD_HDR_MEM        = euimage_bind_func("euimg_load_hdr_mem", {C_POINTER, EU_C_SIZE_T, C_FLOAT, C_INT}, EU_C_PTR),
	-- C binding: `int euimg_probe(const char *path, int *out_w, int *out_h, int *out_ch, int *out_hdr)`.
	C_EUIMG_PROBE               = euimage_bind_func("euimg_probe", {C_POINTER, C_POINTER, C_POINTER, C_POINTER, C_POINTER}, C_INT),
	-- C binding: `int euimg_probe_mem(const uint8_t *data, size_t len, int *out_w, int *out_h, int *out_ch, int *out_hdr)`.
	C_EUIMG_PROBE_MEM           = euimage_bind_func("euimg_probe_mem", {C_POINTER, EU_C_SIZE_T, C_POINTER, C_POINTER, C_POINTER, C_POINTER}, C_INT),
	-- C binding: `void euimg_free(euimg_image_t *img)`.
	C_EUIMG_FREE                = euimage_bind_proc("euimg_free", {EU_C_PTR}),
	-- C binding: `int euimg_width(const euimg_image_t *img)`.
	C_EUIMG_WIDTH               = euimage_bind_func("euimg_width", {EU_C_PTR}, C_INT),
	-- C binding: `int euimg_height(const euimg_image_t *img)`.
	C_EUIMG_HEIGHT              = euimage_bind_func("euimg_height", {EU_C_PTR}, C_INT),
	-- C binding: `int euimg_save(const euimg_image_t *img, const char *path, int fmt, int quality)`.
	C_EUIMG_SAVE                = euimage_bind_func("euimg_save", {EU_C_PTR, C_POINTER, C_INT, C_INT}, C_INT),
	-- C binding: `int euimg_save_mem(const euimg_image_t *img, int fmt, int quality, uint8_t **out_data, size_t *out_len)`.
	C_EUIMG_SAVE_MEM            = euimage_bind_func("euimg_save_mem", {EU_C_PTR, C_INT, C_INT, C_POINTER, C_POINTER}, C_INT),
	-- C binding: `void euimg_free_mem(void *ptr)`.
	C_EUIMG_FREE_MEM            = euimage_bind_proc("euimg_free_mem", {C_POINTER}),

	-- C binding: `euimg_image_t *euimg_crop(euimg_image_t *img, int x, int y, int w, int h, int in_place)`.
	C_EUIMG_CROP                = euimage_bind_func("euimg_crop", {EU_C_PTR, C_INT, C_INT, C_INT, C_INT, C_INT}, EU_C_PTR),
	-- C binding: `euimg_image_t *euimg_resize(euimg_image_t *img, int new_w, int new_h, int in_place)`.
	C_EUIMG_RESIZE              = euimage_bind_func("euimg_resize", {EU_C_PTR, C_INT, C_INT, C_INT}, EU_C_PTR),
	-- C binding: `euimg_image_t *euimg_thumbnail(euimg_image_t *img, int max_w, int max_h, int in_place)`.
	C_EUIMG_THUMBNAIL           = euimage_bind_func("euimg_thumbnail", {EU_C_PTR, C_INT, C_INT, C_INT}, EU_C_PTR),
	-- C binding: `euimg_image_t *euimg_fit_cover(euimg_image_t *img, int target_w, int target_h, int in_place)`.
	C_EUIMG_FIT_COVER           = euimage_bind_func("euimg_fit_cover", {EU_C_PTR, C_INT, C_INT, C_INT}, EU_C_PTR),
	-- C binding: `euimg_image_t *euimg_rotate_90(euimg_image_t *img, int in_place)`.
	C_EUIMG_ROTATE_90           = euimage_bind_func("euimg_rotate_90", {EU_C_PTR, C_INT}, EU_C_PTR),
	-- C binding: `euimg_image_t *euimg_rotate_180(euimg_image_t *img, int in_place)`.
	C_EUIMG_ROTATE_180          = euimage_bind_func("euimg_rotate_180", {EU_C_PTR, C_INT}, EU_C_PTR),
	-- C binding: `euimg_image_t *euimg_rotate_270(euimg_image_t *img, int in_place)`.
	C_EUIMG_ROTATE_270          = euimage_bind_func("euimg_rotate_270", {EU_C_PTR, C_INT}, EU_C_PTR),
	-- C binding: `euimg_image_t *euimg_rotate(euimg_image_t *img, double angle_deg, uint8_t r, uint8_t g, uint8_t b, uint8_t a, int in_place)`.
	C_EUIMG_ROTATE              = euimage_bind_func("euimg_rotate", {EU_C_PTR, C_DOUBLE, C_UCHAR, C_UCHAR, C_UCHAR, C_UCHAR, C_INT}, EU_C_PTR),
	-- C binding: `euimg_image_t *euimg_flip_h(euimg_image_t *img, int in_place)`.
	C_EUIMG_FLIP_H              = euimage_bind_func("euimg_flip_h", {EU_C_PTR, C_INT}, EU_C_PTR),
	-- C binding: `euimg_image_t *euimg_flip_v(euimg_image_t *img, int in_place)`.
	C_EUIMG_FLIP_V              = euimage_bind_func("euimg_flip_v", {EU_C_PTR, C_INT}, EU_C_PTR),
	-- C binding: `euimg_image_t *euimg_paste(euimg_image_t *dst, const euimg_image_t *src, int dst_x, int dst_y, double opacity, int in_place)`.
	C_EUIMG_PASTE               = euimage_bind_func("euimg_paste", {EU_C_PTR, EU_C_PTR, C_INT, C_INT, C_DOUBLE, C_INT}, EU_C_PTR),
	-- C binding: `euimg_image_t *euimg_grayscale(euimg_image_t *img, int in_place)`.
	C_EUIMG_GRAYSCALE           = euimage_bind_func("euimg_grayscale", {EU_C_PTR, C_INT}, EU_C_PTR),
	-- C binding: `euimg_image_t *euimg_blur(euimg_image_t *img, float radius, int in_place)`.
	C_EUIMG_BLUR                = euimage_bind_func("euimg_blur", {EU_C_PTR, C_FLOAT, C_INT}, EU_C_PTR),
	-- C binding: `euimg_image_t *euimg_brightness_contrast(euimg_image_t *img, float brightness, float contrast, int in_place)`.
	C_EUIMG_BRIGHTNESS_CONTRAST = euimage_bind_func("euimg_brightness_contrast", {EU_C_PTR, C_FLOAT, C_FLOAT, C_INT}, EU_C_PTR),

	-- C binding: `int euimg_get_pixel(const euimg_image_t *img, int x, int y, uint8_t *r, uint8_t *g, uint8_t *b, uint8_t *a)`.
	C_EUIMG_GET_PIXEL           = euimage_bind_func("euimg_get_pixel", {EU_C_PTR, C_INT, C_INT, C_POINTER, C_POINTER, C_POINTER, C_POINTER}, C_INT),
	-- C binding: `int euimg_set_pixel(euimg_image_t *img, int x, int y, uint8_t r, uint8_t g, uint8_t b, uint8_t a)`.
	C_EUIMG_SET_PIXEL           = euimage_bind_func("euimg_set_pixel", {EU_C_PTR, C_INT, C_INT, C_UCHAR, C_UCHAR, C_UCHAR, C_UCHAR}, C_INT),
	-- C binding: `int euimg_get_row(const euimg_image_t *img, int y, uint8_t *out_rgba, size_t buf_bytes)`.
	C_EUIMG_GET_ROW             = euimage_bind_func("euimg_get_row", {EU_C_PTR, C_INT, C_POINTER, EU_C_SIZE_T}, C_INT),
	-- C binding: `int euimg_set_row(euimg_image_t *img, int y, const uint8_t *in_rgba, size_t buf_bytes)`.
	C_EUIMG_SET_ROW             = euimage_bind_func("euimg_set_row", {EU_C_PTR, C_INT, C_POINTER, EU_C_SIZE_T}, C_INT),
	-- C binding: `int euimg_get_region(const euimg_image_t *img, int x, int y, int w, int h, uint8_t *out_rgba, size_t buf_bytes)`.
	C_EUIMG_GET_REGION          = euimage_bind_func("euimg_get_region", {EU_C_PTR, C_INT, C_INT, C_INT, C_INT, C_POINTER, EU_C_SIZE_T}, C_INT),
	-- C binding: `int euimg_set_region(euimg_image_t *img, int x, int y, int w, int h, const uint8_t *in_rgba, size_t buf_bytes)`.
	C_EUIMG_SET_REGION          = euimage_bind_func("euimg_set_region", {EU_C_PTR, C_INT, C_INT, C_INT, C_INT, C_POINTER, EU_C_SIZE_T}, C_INT),
	-- C binding: `int euimg_to_bytes(const euimg_image_t *img, uint8_t *out_rgba, size_t buf_bytes)`.
	C_EUIMG_TO_BYTES            = euimage_bind_func("euimg_to_bytes", {EU_C_PTR, C_POINTER, EU_C_SIZE_T}, C_INT),
	-- C binding: `int euimg_from_bytes(euimg_image_t *img, const uint8_t *in_rgba, size_t buf_bytes)`.
	C_EUIMG_FROM_BYTES          = euimage_bind_func("euimg_from_bytes", {EU_C_PTR, C_POINTER, EU_C_SIZE_T}, C_INT),
	-- C binding: `uint8_t *euimg_data_ptr(euimg_image_t *img)`.
	C_EUIMG_DATA_PTR            = euimage_bind_func("euimg_data_ptr", {EU_C_PTR}, C_POINTER),
	-- C binding: `size_t euimg_byte_size(const euimg_image_t *img)`.
	C_EUIMG_BYTE_SIZE           = euimage_bind_func("euimg_byte_size", {EU_C_PTR}, EU_C_SIZE_T),
	-- C binding: `int euimg_fill_rect(euimg_image_t *img, int x, int y, int w, int h, uint8_t r, uint8_t g, uint8_t b, uint8_t a)`.
	C_EUIMG_FILL_RECT           = euimage_bind_func("euimg_fill_rect", {EU_C_PTR, C_INT, C_INT, C_INT, C_INT, C_UCHAR, C_UCHAR, C_UCHAR, C_UCHAR}, C_INT),

	-- C binding: `euimg_exif_t *euimg_exif_file(const char *path)`.
	C_EUIMG_EXIF_FILE           = euimage_bind_func("euimg_exif_file", {C_POINTER}, EU_C_PTR),
	-- C binding: `euimg_exif_t *euimg_exif_mem(const uint8_t *data, size_t len)`.
	C_EUIMG_EXIF_MEM            = euimage_bind_func("euimg_exif_mem", {C_POINTER, EU_C_SIZE_T}, EU_C_PTR),
	-- C binding: `void euimg_exif_free(euimg_exif_t *exif)`.
	C_EUIMG_EXIF_FREE           = euimage_bind_proc("euimg_exif_free", {EU_C_PTR}),
	-- C binding: `int euimg_exif_count(const euimg_exif_t *exif)`.
	C_EUIMG_EXIF_COUNT          = euimage_bind_func("euimg_exif_count", {EU_C_PTR}, C_INT),
	-- C binding: `const char *euimg_exif_key(const euimg_exif_t *exif, int index)`.
	C_EUIMG_EXIF_KEY            = euimage_bind_func("euimg_exif_key", {EU_C_PTR, C_INT}, C_POINTER),
	-- C binding: `int euimg_exif_type(const euimg_exif_t *exif, int index)`.
	C_EUIMG_EXIF_TYPE           = euimage_bind_func("euimg_exif_type", {EU_C_PTR, C_INT}, C_INT),
	-- C binding: `int euimg_exif_int(const euimg_exif_t *exif, int index)`.
	C_EUIMG_EXIF_INT            = euimage_bind_func("euimg_exif_int", {EU_C_PTR, C_INT}, C_INT),
	-- C binding: `double euimg_exif_double(const euimg_exif_t *exif, int index)`.
	C_EUIMG_EXIF_DOUBLE         = euimage_bind_func("euimg_exif_double", {EU_C_PTR, C_INT}, C_DOUBLE),
	-- C binding: `const char *euimg_exif_string(const euimg_exif_t *exif, int index)`.
	C_EUIMG_EXIF_STRING         = euimage_bind_func("euimg_exif_string", {EU_C_PTR, C_INT}, C_POINTER)
