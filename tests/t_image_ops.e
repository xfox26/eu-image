-- Test suite: Geometry & filters (in_place=1 vs 0, strong exception safety),
-- Porter-Duff paste, batch & zero-copy pixel access, and bounds rejection.

include std/machine.e
include std/text.e
include ext/image/image.e

integer g_pass = 0
integer g_fail = 0

procedure check(integer cond, sequence msg)
	if cond then
		g_pass += 1
	else
		g_fail += 1
		printf(2, "FAIL [ops]: %s\n", {msg})
	end if
end procedure

procedure check_eq(object got, object expected, sequence msg)
	if equal(got, expected) then
		g_pass += 1
	else
		g_fail += 1
		printf(2, "FAIL [ops]: %s\n  got:      %s\n  expected: %s\n", {
			msg, sprint(got), sprint(expected)
		})
	end if
end procedure

-- 1. Asymmetric 4x2 image for exact 0-based geometry verification
atom im = img_create(4, 2, {0, 0, 0, 255})
check(im != 0, "create 4x2")
check_eq(img_set_pixel(im, 0, 0, {255, 0, 0, 255}), 1, "set TL red")
check_eq(img_set_pixel(im, 3, 0, {0, 255, 0, 255}), 1, "set TR green")
check_eq(img_set_pixel(im, 0, 1, {0, 0, 255, 255}), 1, "set BL blue")
check_eq(img_set_pixel(im, 3, 1, {255, 255, 0, 255}), 1, "set BR yellow")

-- Out-of-range pixel access rejected
check_eq(img_get_pixel(im, -1, 0), -1, "get_pixel x=-1 rejected")
check_eq(img_get_pixel(im, 4, 0), -1, "get_pixel x=4 rejected")
check_eq(img_get_pixel(im, 0, 2), -1, "get_pixel y=2 rejected")
check_eq(img_set_pixel(im, 0, 2, {1, 2, 3, 4}), 0, "set_pixel y=2 rejected")
check_eq(img_set_pixel(im, 0, 0, {300, 0, 0, 255}), 0, "set_pixel invalid component rejected")

-- 2. Rotations & flips with in_place = 0 (original stays 4x2)
atom r90 = img_rotate_90(im, 0)
check(r90 != 0 and r90 != im, "rotate_90 in_place=0 new handle")
check_eq(img_info(im), {4, 2}, "original unchanged after rotate_90(0)")
check_eq(img_info(r90), {2, 4}, "rotate_90 dims")
check_eq(img_get_pixel(r90, 1, 0), {255, 0, 0, 255}, "rotate_90 TL->TR")
img_free(r90)

atom r180 = img_rotate_180(im, 0)
check_eq(img_get_pixel(r180, 3, 1), {255, 0, 0, 255}, "rotate_180 TL->BR")
img_free(r180)

atom r270 = img_rotate_270(im, 0)
check_eq(img_info(r270), {2, 4}, "rotate_270 dims")
check_eq(img_get_pixel(r270, 0, 3), {255, 0, 0, 255}, "rotate_270 TL->BL")
img_free(r270)

atom fh = img_flip_h(im, 0)
check_eq(img_get_pixel(fh, 3, 0), {255, 0, 0, 255}, "flip_h TL->TR")
img_free(fh)

atom fv = img_flip_v(im, 0)
check_eq(img_get_pixel(fv, 0, 1), {255, 0, 0, 255}, "flip_v TL->BL")
img_free(fv)

-- 3. in_place = 1 default + strong exception safety on failure
atom work = img_clone(im)
check_eq(img_flip_h(work), work, "flip_h default in_place=1 returns same handle")
check_eq(img_get_pixel(work, 3, 0), {255, 0, 0, 255}, "flip_h mutated work")
check_eq(img_crop(work, 2, 0, 3, 2), 0, "out-of-bounds crop fails")
check_eq(img_info(work), {4, 2}, "strong exception safety: work dims intact")
check_eq(img_get_pixel(work, 3, 0), {255, 0, 0, 255}, "strong exception safety: work pixels intact")

check_eq(img_crop(work, 1, 0, 2, 2), work, "valid in_place crop")
check_eq(img_info(work), {2, 2}, "cropped dims 2x2")
img_free(work)

-- 4. Resize, thumbnail, fit_cover, arbitrary rotate
atom big = img_create(80, 40, {100, 120, 140, 255})
atom th = img_thumbnail(big, 30, 30, 0)
check_eq(img_info(th), {30, 15}, "thumbnail preserves 2:1 ratio")
img_free(th)

-- Thumbnail does not upscale smaller images; in_place=0 still clones
atom small = img_create(10, 10, {1, 2, 3, 255})
atom th_no_up = img_thumbnail(small, 50, 50, 0)
check(th_no_up != 0 and th_no_up != small, "thumbnail(in_place=0) clones when smaller")
check_eq(img_info(th_no_up), {10, 10}, "thumbnail does not upscale")
img_free(th_no_up)
img_free(small)

atom cov = img_fit_cover(big, 32, 32, 0)
check_eq(img_info(cov), {32, 32}, "fit_cover exact 32x32")
img_free(cov)

atom rs = img_resize(big, 20, 25, 0)
check_eq(img_info(rs), {20, 25}, "resize 20x25")
img_free(rs)

atom rot = img_rotate(big, 35.0, {10, 20, 30, 0}, 0)
check(rot != 0 and img_width(rot) > 80 and img_height(rot) > 40, "arbitrary rotate expands canvas")
check_eq(img_get_pixel(rot, 0, 0), {10, 20, 30, 0}, "arbitrary rotate corner bg_rgba")
img_free(rot)

-- 5. Paste (Porter-Duff source-over + clipping + self-paste) & filters
atom ov = img_create(10, 10, {255, 0, 0, 255})
check_eq(img_paste(big, ov, -2, -2, 0.5), big, "paste clipped negative coords")
object pasted_px = img_get_pixel(big, 0, 0)
check(sequence(pasted_px) and pasted_px[1] > 160 and pasted_px[2] < 80, "Porter-Duff alpha blend")
check_eq(img_paste(big, big, 40, 20, 0.5), big, "self-paste safe")
check_eq(img_paste(big, ov, 0, 0, 1.5), 0, "paste invalid opacity > 1.0 rejected")
img_free(ov)

atom gf = img_create(4, 4, {200, 100, 50, 128})
check_eq(img_grayscale(gf), gf, "grayscale in_place=1")
object gpx = img_get_pixel(gf, 0, 0)
check(gpx[1] = gpx[2] and gpx[2] = gpx[3] and gpx[4] = 128, "grayscale Rec.709 preserves alpha")
check_eq(img_blur(gf, 1.5), gf, "blur in_place=1")
check_eq(img_blur(gf, -1.0), 0, "blur negative radius rejected")
check_eq(img_brightness_contrast(gf, 0.1, 0.2), gf, "brightness_contrast in_place=1")
check_eq(img_brightness_contrast(gf, 1.5, 0.0), 0, "brightness > 1.0 rejected")
img_free(gf)

-- 6. Batch & zero-copy pixel round-trips + invalid size rejections
atom px_im = img_create(8, 6, {0, 0, 0, 255})
check_eq(img_byte_size(px_im), 8 * 6 * 4, "byte_size")
check(img_data_ptr(px_im) != 0, "data_ptr non-zero")
check_eq(img_data_ptr(0), 0, "data_ptr(0) = 0")
check_eq(img_byte_size(0), 0, "byte_size(0) = 0")

-- fill_rect + bounds checks
check_eq(img_fill_rect(px_im, 2, 1, 3, 2, {11, 22, 33, 44}), 1, "fill_rect valid")
check_eq(img_get_pixel(px_im, 4, 2), {11, 22, 33, 44}, "fill_rect interior pixel")
check_eq(img_fill_rect(px_im, 6, 1, 3, 2, {0, 0, 0, 255}), 0, "fill_rect OOB width rejected")
check_eq(img_fill_rect(px_im, 0, 0, 0, 2, {0, 0, 0, 255}), 0, "fill_rect w=0 rejected")

-- get_row / set_row
object row1 = img_get_row(px_im, 1)
check(sequence(row1) and length(row1) = 8 * 4, "get_row length")
check_eq(row1[2 * 4 + 1 .. 2 * 4 + 4], {11, 22, 33, 44}, "get_row pixel match")
row1[1] = 99
check_eq(img_set_row(px_im, 1, row1), 1, "set_row valid")
check_eq(img_get_pixel(px_im, 0, 1), {99, 0, 0, 255}, "set_row round-trip")
check_eq(img_set_row(px_im, 1, {1, 2, 3}), 0, "set_row undersized buffer rejected")
check_eq(img_get_row(px_im, 6), -1, "get_row OOB y rejected")

-- get_region / set_region
object reg = img_get_region(px_im, 2, 1, 3, 2)
check(sequence(reg) and length(reg) = 3 * 2 * 4, "get_region length")
check_eq(img_set_region(px_im, 4, 3, 3, 2, reg), 1, "set_region valid")
check_eq(img_get_pixel(px_im, 4, 3), {11, 22, 33, 44}, "set_region round-trip")
check_eq(img_get_region(px_im, 6, 3, 3, 2), -1, "get_region OOB rejected")
check_eq(img_set_region(px_im, 4, 3, 3, 2, {1, 2}), 0, "set_region undersized rejected")

-- to_bytes / from_bytes / zero-copy data_ptr
object full_bytes = img_to_bytes(px_im)
check(sequence(full_bytes) and length(full_bytes) = img_byte_size(px_im), "to_bytes length")
full_bytes[1] = 123
check_eq(img_from_bytes(px_im, full_bytes), 1, "from_bytes valid")
check_eq(peek(img_data_ptr(px_im)), 123, "data_ptr reflects from_bytes zero-copy")
check_eq(img_from_bytes(px_im, {1, 2, 3}), 0, "from_bytes undersized rejected")

img_free(px_im)
img_free(big)
img_free(im)

printf(1, "t_image_ops: %d passed, %d failed\n", {g_pass, g_fail})
if g_fail > 0 then
	abort(1)
end if
