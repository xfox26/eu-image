-- Demo 01: Basic Probe, Load, Resize, Fit-Cover, and WebP/PNG Export
--
-- Run from repo root:
--   eui demo/ext/image/01_basic_resize_webp.ex

include std/filesys.e
include ext/image/image.e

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

-- 1. Probe dimensions without decoding pixels
object info = img_probe(src_path)
if atom(info) then
	printf(2, "Probe failed: %s\n", {img_last_error()})
	abort(1)
end if
printf(1, "Probed %s -> raw %dx%d, channels=%d, hdr=%d\n", {src_path} & info)

-- 2. Load with automatic EXIF orientation (120x160 ori=6 -> 160x120 upright)
atom im = img_load(src_path)
if im = 0 then
	printf(2, "Load failed: %s\n", {img_last_error()})
	abort(1)
end if
printf(1, "Loaded upright dimensions: %dx%d\n", img_info(im))

-- 3. Proportional thumbnail (in_place = 0 keeps original intact)
atom thumb = img_thumbnail(im, 96, 96, 0)
printf(1, "Thumbnail (96x96 box): %dx%d\n", img_info(thumb))
img_save(thumb, out_dir & SLASH & "01_thumb.webp", 85)
img_free(thumb)

-- 4. Square cover crop (in_place = 1 default)
img_fit_cover(im, 80, 80)
printf(1, "Fit-cover square: %dx%d\n", img_info(im))
img_save(im, out_dir & SLASH & "01_cover.png")
img_free(im)

-- 5. One-line Layer 1 helper
img_make_thumbnail(src_path, out_dir & SLASH & "01_quick.webp", 64, 64, 80)
puts(1, "Demo 01 complete -> demo/ext/image/out/01_*.{webp,png}\n")
