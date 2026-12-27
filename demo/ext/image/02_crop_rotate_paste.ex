-- Demo 02: Crop, Rotate, Flip, Porter-Duff Alpha Paste, and Filters
--
-- Run from repo root:
--   eui demo/ext/image/02_crop_rotate_paste.ex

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

atom photo = img_load(assets_dir & SLASH & "sample_photo.jpg")
atom badge = img_load(assets_dir & SLASH & "sample_badge.png")
if photo = 0 or badge = 0 then
	printf(2, "Load failed: %s\n", {img_last_error()})
	abort(1)
end if

-- Non-destructive branch (in_place = 0): crop + grayscale + blur
atom blurred_gray = img_crop(photo, 20, 10, 120, 100, 0)
img_grayscale(blurred_gray)
img_blur(blurred_gray, 2.5)
img_save(blurred_gray, out_dir & SLASH & "02_gray_blur.png")
img_free(blurred_gray)

-- Resize badge and composite onto original photo with 85% opacity
atom small_badge = img_resize(badge, 40, 40, 0)
img_rotate(small_badge, 15.0, {0, 0, 0, 0})
img_paste(photo, small_badge, 8, 8, 0.85)

-- Also draw a 0-based accent border strip and adjust brightness/contrast
img_fill_rect(photo, 0, img_height(photo) - 6, img_width(photo), 6, {255, 200, 40, 255})
img_brightness_contrast(photo, 0.05, 0.12)
img_save(photo, out_dir & SLASH & "02_composited.webp", 90)

-- Demonstrate exact 90-degree rotation and horizontal flip
atom flipped = img_flip_h(photo, 0)
img_rotate_90(flipped)
img_save(flipped, out_dir & SLASH & "02_flipped_rot90.png")

img_free(flipped)
img_free(small_badge)
img_free(badge)
img_free(photo)
puts(1, "Demo 02 complete -> demo/ext/image/out/02_*.{png,webp}\n")
