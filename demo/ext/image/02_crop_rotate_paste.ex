-- Demo 02: Crop, Rotate, Flip, Porter-Duff Alpha Paste, and Filters
-- ============================================================================
-- Demonstrates 0-based coordinates, non-destructive (`in_place = 0`) vs in-place
-- (`in_place = 1`) transforms, arbitrary-angle bilinear rotation, Porter-Duff
-- `source-over` alpha compositing, rectangle fills, and color/blur filters.
--
-- Run from the repository or Bundle root:
--   eui demo/ext/image/02_crop_rotate_paste.ex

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

-- Load the upright base photo (160x120) and a transparent PNG badge (64x64 RGBA)
atom photo = img_load(assets_dir & SLASH & "sample_photo.jpg")
atom badge = img_load(assets_dir & SLASH & "sample_badge.png")
if photo = 0 or badge = 0 then
	printf(2, "Load failed: %s\n", {img_last_error()})
	abort(1)
end if

-- Step 1: Non-destructive branch (`in_place = 0`).
-- Crop the 0-based rectangle `(x=20, y=10, w=120, h=100)` into a new handle,
-- then apply Rec.709 grayscale and a 3-pass separable blur in place on the copy.
atom blurred_gray = img_crop(photo, 20, 10, 120, 100, 0)
img_grayscale(blurred_gray)
img_blur(blurred_gray, 2.5)
img_save(blurred_gray, out_dir & SLASH & "02_gray_blur.png")
img_free(blurred_gray)

-- Step 2: Resize the badge to 40x40 (`in_place = 0` keeps `badge` intact),
-- rotate it 15 degrees clockwise onto a transparent `{0, 0, 0, 0}` canvas,
-- and composite it onto `photo` at `(8, 8)` with 85% opacity (Porter-Duff source-over).
atom small_badge = img_resize(badge, 40, 40, 0)
img_rotate(small_badge, 15.0, {0, 0, 0, 0})
img_paste(photo, small_badge, 8, 8, 0.85)

-- Step 3: Draw a 6px-tall accent bar along the bottom edge using 0-based coordinates,
-- then gently boost brightness (+0.05) and contrast (+0.12) before saving as WebP.
img_fill_rect(photo, 0, img_height(photo) - 6, img_width(photo), 6, {255, 200, 40, 255})
img_brightness_contrast(photo, 0.05, 0.12)
img_save(photo, out_dir & SLASH & "02_composited.webp", 90)

-- Step 4: Exact lossless 90-degree rotation and horizontal flip.
atom flipped = img_flip_h(photo, 0)
img_rotate_90(flipped)
img_save(flipped, out_dir & SLASH & "02_flipped_rot90.png")

img_free(flipped)
img_free(small_badge)
img_free(badge)
img_free(photo)
puts(1, "Demo 02 complete -> demo/ext/image/out/02_*.{png,webp}\n")
