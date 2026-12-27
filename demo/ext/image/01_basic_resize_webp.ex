-- Demo 01: Basic Probe, Load, Resize, Fit-Cover, and WebP/PNG Export
-- ============================================================================
-- Shows the Layer 1 "Euphoria style" workflow in `ext/image/image.e` (`namespace img`):
--   1. Inspect image dimensions without decoding pixels (`img_probe`)
--   2. Load an image into C RGBA8 memory (`img_load`, auto-orienting via EXIF)
--   3. Create a non-destructive thumbnail (`in_place = 0`) and save as WebP
--   4. Crop-to-cover a square in place (`in_place = 1` default) and save as PNG
--   5. Convert and resize a file in a single line (`img_make_thumbnail`)
--
-- Run from the repository or Bundle root:
--   eui demo/ext/image/01_basic_resize_webp.ex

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

sequence src_path = assets_dir & SLASH & "sample_photo.jpg"
printf(1, "eu-image version: %s\n", {img_version()})

-- Step 1: Probe image headers on disk without allocating or decoding the full pixel buffer.
-- Returns `{width, height, channels, is_hdr}` on success, or `-1` on error.
object info = img_probe(src_path)
if atom(info) then
	printf(2, "Probe failed: %s\n", {img_last_error()})
	abort(1)
end if
printf(1, "Probed %s -> raw %dx%d, channels=%d, hdr=%d\n", {src_path} & info)

-- Step 2: Load the JPEG into contiguous C RGBA8 memory behind an opaque handle (`atom`).
-- `auto_orient = 1` (the default) automatically rotates `sample_photo.jpg` (120x160, EXIF
-- orientation = 6) into its upright 160x120 orientation.
atom im = img_load(src_path)
if im = 0 then
	printf(2, "Load failed: %s\n", {img_last_error()})
	abort(1)
end if
printf(1, "Loaded upright dimensions: %dx%d\n", img_info(im))

-- Step 3: Proportional thumbnail with `in_place = 0`.
-- Passing `0` as the last parameter creates a NEW image handle and leaves `im` untouched.
-- Quality `85` encodes lossy WebP; EXIF/GPS metadata is stripped automatically on save.
atom thumb = img_thumbnail(im, 96, 96, 0)
printf(1, "Thumbnail (96x96 box): %dx%d\n", img_info(thumb))
img_save(thumb, out_dir & SLASH & "01_thumb.webp", 85)
img_free(thumb) -- Always release every handle you own

-- Step 4: Square cover crop with `in_place = 1` (the default).
-- Scales proportionally to cover 80x80 and center-crops directly inside `im`.
img_fit_cover(im, 80, 80)
printf(1, "Fit-cover square: %dx%d\n", img_info(im))
img_save(im, out_dir & SLASH & "01_cover.png")
img_free(im)

-- Step 5: Layer 1 convenience one-liner that loads, thumbnails, saves, and frees internally.
img_make_thumbnail(src_path, out_dir & SLASH & "01_quick.webp", 64, 64, 80)
puts(1, "Demo 01 complete -> demo/ext/image/out/01_*.{webp,png}\n")
