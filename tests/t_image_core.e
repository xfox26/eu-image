-- Test suite: Lifecycle, probe, formats (PNG/JPEG/WebP/BMP/TGA/GIF),
-- decompression bomb limits, 1-line helpers, and thread-local errors.

include std/filesys.e
include std/text.e
include ext/image/image.e

integer g_pass = 0
integer g_fail = 0

procedure check(integer cond, sequence msg)
	if cond then
		g_pass += 1
	else
		g_fail += 1
		printf(2, "FAIL [core]: %s\n", {msg})
	end if
end procedure

procedure check_eq(object got, object expected, sequence msg)
	if equal(got, expected) then
		g_pass += 1
	else
		g_fail += 1
		printf(2, "FAIL [core]: %s\n  got:      %s\n  expected: %s\n", {
			msg, sprint(got), sprint(expected)
		})
	end if
end procedure

procedure cleanup_file(sequence path)
	if file_exists(path) then
		delete_file(path)
	end if
end procedure

-- 1. Version & error diagnostics
check(length(img_version()) > 0, "img_version non-empty")
img_clear_error()
check_eq(img_last_error(), "", "img_last_error initially empty")

-- 2. Lifecycle: create, clone, width, height, info, free
atom im = img_create(24, 12, {10, 20, 30, 200})
check(im != 0, "img_create 24x12")
check_eq(img_width(im), 24, "img_width")
check_eq(img_height(im), 12, "img_height")
check_eq(img_info(im), {24, 12}, "img_info")
check_eq(img_get_pixel(im, 0, 0), {10, 20, 30, 200}, "initial RGBA pixel")

-- Packed 0xRRGGBBAA color constructor
atom im_packed = img_create(4, 4, #11223344)
check(im_packed != 0, "img_create packed color")
check_eq(img_get_pixel(im_packed, 3, 3), {#11, #22, #33, #44}, "packed RGBA pixel")
img_free(im_packed)

-- Invalid color / zero dims
check_eq(img_create(0, 10), 0, "create width=0 fails")
check(length(img_last_error()) > 0, "error message set on invalid create")
img_clear_error()
check_eq(img_create(4, 4, {1, 2}), 0, "create invalid rgba tuple fails")

atom cl = img_clone(im)
check(cl != 0 and cl != im, "img_clone distinct handle")
check_eq(img_info(cl), {24, 12}, "clone dims")
check_eq(img_set_pixel(cl, 0, 0, {255, 255, 255, 255}), 1, "mutate clone")
check_eq(img_get_pixel(im, 0, 0), {10, 20, 30, 200}, "original unaffected by clone mutation")
img_free(cl)
img_free(0) -- 0-safe

-- 3. Memory save/probe/load round-trips across all output formats
sequence fmts = {
	IMG_FMT_PNG,
	IMG_FMT_JPEG,
	IMG_FMT_WEBP,
	IMG_FMT_WEBP_LOSSLESS,
	IMG_FMT_BMP,
	IMG_FMT_TGA
}
for i = 1 to length(fmts) do
	integer fmt = fmts[i]
	object enc = img_save_mem(im, fmt, 90)
	check(sequence(enc) and length(enc) > 12, sprintf("save_mem fmt=%d", {fmt}))
	object pr = img_probe_mem(enc)
	check(sequence(pr) and length(pr) = 4, sprintf("probe_mem fmt=%d", {fmt}))
	check_eq(pr[1], 24, sprintf("probe width fmt=%d", {fmt}))
	check_eq(pr[2], 12, sprintf("probe height fmt=%d", {fmt}))
	check_eq(pr[4], 0, sprintf("probe is_hdr=0 fmt=%d", {fmt}))

	atom dec = img_load_mem(enc)
	check(dec != 0, sprintf("load_mem fmt=%d", {fmt}))
	check_eq(img_info(dec), {24, 12}, sprintf("decoded dims fmt=%d", {fmt}))
	if fmt = IMG_FMT_PNG or fmt = IMG_FMT_WEBP_LOSSLESS then
		check_eq(img_get_pixel(dec, 12, 6), {10, 20, 30, 200}, sprintf("lossless pixel fmt=%d", {fmt}))
	end if
	img_free(dec)
end for

-- IMG_FMT_AUTO invalid in img_save_mem
check_eq(img_save_mem(im, IMG_FMT_AUTO, 0), -1, "save_mem rejects AUTO")

-- 4. Minimal valid 2x1 GIF89a decode test
sequence gif2x1 = {
	'G','I','F','8','9','a',
	2,0, 1,0, #80, 0, 0,
	255,0,0, 0,255,0,
	#2C, 0,0, 0,0, 2,0, 1,0, 0,
	2, 2, #44, #0A, 0,
	#3B
}
object gif_probe = img_probe_mem(gif2x1)
check_eq(gif_probe, {2, 1, 4, 0}, "GIF probe_mem")
atom gif_im = img_load_mem(gif2x1)
check(gif_im != 0, "GIF load_mem")
check_eq(img_get_pixel(gif_im, 0, 0), {255, 0, 0, 255}, "GIF pixel 0")
check_eq(img_get_pixel(gif_im, 1, 0), {0, 255, 0, 255}, "GIF pixel 1")
img_free(gif_im)

-- 5. Disk save/probe/load & Layer 1 one-liners
sequence tmp_png = "t_core_tmp.png"
sequence tmp_webp = "t_core_tmp.webp"
sequence tmp_thumb = "t_core_thumb.webp"
cleanup_file(tmp_png)
cleanup_file(tmp_webp)
cleanup_file(tmp_thumb)

check_eq(img_save(im, tmp_png), 1, "img_save PNG auto-fmt")
check_eq(img_probe(tmp_png), {24, 12, 4, 0}, "img_probe PNG")
check_eq(img_convert(tmp_png, tmp_webp, 85), 1, "img_convert PNG -> WebP")
check_eq(img_probe(tmp_webp), {24, 12, 4, 0}, "img_probe converted WebP")
check_eq(img_make_thumbnail(tmp_png, tmp_thumb, 12, 12, 85), 1, "img_make_thumbnail")
atom th_im = img_load(tmp_thumb)
check(th_im != 0 and equal(img_info(th_im), {12, 6}), "thumbnail dims 12x6")
img_free(th_im)

-- 6. Decompression bomb protection
check_eq(img_get_max_dimensions(), {16384, 16384}, "default max dimensions")
check_eq(img_set_max_dimensions(0, 100), 0, "reject max_w=0")
check_eq(img_set_max_dimensions(16, 16), 1, "set small max_dimensions 16x16")
check_eq(img_create(17, 8), 0, "create exceeding max_dimensions rejected")
check_eq(img_load(tmp_png), 0, "load 24x12 rejected when limit is 16x16")
check(sequence(img_probe(tmp_png)), "probe still inspects oversized image safely")
check_eq(img_set_max_dimensions(16384, 16384), 1, "restore default max_dimensions")

-- Error paths
check_eq(img_load("nonexistent_file_xyz_123.png"), 0, "load missing file returns 0")
check(length(img_last_error()) > 0, "error populated on missing file")
check_eq(img_probe("nonexistent_file_xyz_123.png"), -1, "probe missing file returns -1")
check_eq(img_load_mem({}), 0, "load_mem empty returns 0")
check_eq(img_load_mem({1, 2, 3, 4}), 0, "load_mem garbage returns 0")
check_eq(img_info(0), -1, "img_info(0) returns -1")

cleanup_file(tmp_png)
cleanup_file(tmp_webp)
cleanup_file(tmp_thumb)
img_free(im)

printf(1, "t_image_core: %d passed, %d failed\n", {g_pass, g_fail})
if g_fail > 0 then
	abort(1)
end if
