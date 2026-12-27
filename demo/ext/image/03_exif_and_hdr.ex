-- Demo 03: Read-Only EXIF Inspection, Privacy Strip, and HDR Tone Mapping
-- ============================================================================
-- Shows how `eu-image` handles camera metadata and High Dynamic Range images:
--   1. `img_exif_file()` returns a pure Euphoria `{{key, val}, ...}` sequence
--      (zero `std/map.e` handles, safe to send across threads)
--   2. `img_exif_get()` performs safe lookups with fallback defaults
--   3. Saving any image automatically strips EXIF & GPS tags for privacy
--   4. `img_load_hdr()` converts Radiance `.hdr` floats to sRGB RGBA8 using
--      either `IMG_TONEMAP_ACES` or `IMG_TONEMAP_REINHARD`
--
-- Run from the repository or Bundle root:
--   eui demo/ext/image/03_exif_and_hdr.ex

include std/filesys.e
include ext/image/image.e

-- NOTE (Demo/Test Automation Helper Only):
-- `script_dir()` below is ONLY a path-resolution helper used for automated testing
-- and for locating the bundled `assets/` folder regardless of your current working
-- directory. It is NOT part of `eu-image` and is NOT needed in your own programs,
-- where you simply pass your image paths directly to `img_load()` / `img_save()`.
function script_dir()
	if file_exists("demo" & SLASH & "ext" & SLASH & "image" & SLASH & "assets" & SLASH & "sample_photo.jpg") then
		return "demo" & SLASH & "ext" & SLASH & "image"
	end if
	if file_exists("assets" & SLASH & "sample_photo.jpg") then
		return "."
	end if
	sequence cmd = command_line()
	sequence p = pathname(cmd[2])
	if length(p) = 0 then
		return "."
	end if
	return p
end function

sequence base_dir = script_dir()
sequence assets_dir = base_dir & SLASH & "assets"
sequence out_dir = base_dir & SLASH & "out"
create_directory(out_dir)

-- Step 1: Parse EXIF metadata (JPEG APP1 or WebP RIFF EXIF).
-- Returns `{}` when an image has no EXIF, or `-1` on I/O error.
sequence jpg_path = assets_dir & SLASH & "sample_photo.jpg"
object exif = img_exif_file(jpg_path)
if atom(exif) then
	printf(2, "EXIF read error: %s\n", {img_last_error()})
	abort(1)
end if

printf(1, "EXIF entries in %s (%d total):\n", {jpg_path, length(exif)})
for i = 1 to length(exif) do
	printf(1, "  %-14s = ", {exif[i][1]})
	object v = exif[i][2]
	if sequence(v) then
		printf(1, "\"%s\"\n", {v})
	else
		printf(1, "%g\n", {v})
	end if
end for

-- Look up individual fields with `img_exif_get(exif, key, default_val)`
printf(1, "Helper lookup: camera=%s %s, orientation=%d, ISO=%d\n", {
	img_exif_get(exif, "make", "unknown"),
	img_exif_get(exif, "model", "unknown"),
	img_exif_get(exif, "orientation", 1),
	img_exif_get(exif, "iso", 0)
})

-- Step 2: Re-encoding/saving strips all EXIF and GPS tags automatically.
-- `img_convert()` also auto-orients the pixels before saving.
sequence clean_jpg = out_dir & SLASH & "03_stripped.jpg"
img_convert(jpg_path, clean_jpg, 90)
object stripped_exif = img_exif_file(clean_jpg)
printf(1, "After img_convert() -> EXIF entry count = %d (GPS/EXIF stripped)\n", {length(stripped_exif)})

-- Step 3: Load a Radiance `.hdr` file and compare ACES vs Reinhard tone mapping.
sequence hdr_path = assets_dir & SLASH & "sample_hdr.hdr"
atom hdr_aces = img_load_hdr(hdr_path, 1.0, IMG_TONEMAP_ACES)
atom hdr_rein = img_load_hdr(hdr_path, 1.0, IMG_TONEMAP_REINHARD)
if hdr_aces = 0 or hdr_rein = 0 then
	printf(2, "HDR load failed: %s\n", {img_last_error()})
	abort(1)
end if
img_save(hdr_aces, out_dir & SLASH & "03_hdr_aces.png")
img_save(hdr_rein, out_dir & SLASH & "03_hdr_reinhard.png")

-- Inspect the bright HDR sun pixel `(72, 14)` after tone mapping & sRGB gamma
printf(1, "HDR sun pixel ACES=", {})
print(1, img_get_pixel(hdr_aces, 72, 14))
printf(1, " vs Reinhard=", {})
print(1, img_get_pixel(hdr_rein, 72, 14))
puts(1, "\n")

img_free(hdr_aces)
img_free(hdr_rein)
puts(1, "Demo 03 complete -> demo/ext/image/out/03_*.{jpg,png}\n")
