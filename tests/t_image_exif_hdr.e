-- Test suite: EXIF II/MM (JPEG APP1 + WebP RIFF EXIF), auto-orientation 1..8,
-- EXIF/GPS strip on save, malformed EXIF resilience, and Radiance HDR (ACES/Reinhard + NaN/Inf).

include std/filesys.e
include std/math.e
include std/text.e
include ext/image/image.e

integer g_pass = 0
integer g_fail = 0

procedure check(integer cond, sequence msg)
	if cond then
		g_pass += 1
	else
		g_fail += 1
		printf(2, "FAIL [exif_hdr]: %s\n", {msg})
	end if
end procedure

procedure check_eq(object got, object expected, sequence msg)
	if equal(got, expected) then
		g_pass += 1
	else
		g_fail += 1
		printf(2, "FAIL [exif_hdr]: %s\n  got:      %s\n  expected: %s\n", {
			msg, sprint(got), sprint(expected)
		})
	end if
end procedure

procedure check_near(atom got, atom expected, atom tol, sequence msg)
	if abs(got - expected) <= tol then
		g_pass += 1
	else
		g_fail += 1
		printf(2, "FAIL [exif_hdr]: %s (got=%g expected=%g)\n", {msg, got, expected})
	end if
end procedure

function u16_bytes(integer v, integer be)
	if be then
		return {and_bits(floor(v / 256), #FF), and_bits(v, #FF)}
	end if
	return {and_bits(v, #FF), and_bits(floor(v / 256), #FF)}
end function

function u32_bytes(atom v, integer be)
	integer b0 = and_bits(floor(v / #1000000), #FF)
	integer b1 = and_bits(floor(v / #10000), #FF)
	integer b2 = and_bits(floor(v / #100), #FF)
	integer b3 = and_bits(floor(v), #FF)
	if be then
		return {b0, b1, b2, b3}
	end if
	return {b3, b2, b1, b0}
end function

function build_min_tiff(integer be, integer ori)
	sequence hdr
	if be then
		hdr = {'M','M',0,#2A}
	else
		hdr = {'I','I',#2A,0}
	end if
	-- IFD0 at offset 8, 1 tag (Orientation SHORT inline)
	sequence buf = hdr & u32_bytes(8, be) & u16_bytes(1, be)
	buf &= u16_bytes(#0112, be) & u16_bytes(3, be) & u32_bytes(1, be) & u16_bytes(ori, be) & {0, 0}
	buf &= u32_bytes(0, be)
	return buf
end function

function append_webp_exif(sequence webp, sequence tiff)
	sequence pad = {}
	if remainder(length(tiff), 2) != 0 then
		pad = {0}
	end if
	sequence out = webp & "EXIF" & u32_bytes(length(tiff), 0) & tiff & pad
	sequence riff_sz = u32_bytes(length(out) - 8, 0)
	out[5..8] = riff_sz
	return out
end function

-- 1. Bundled sample_photo.jpg EXIF (II little-endian JPEG APP1)
sequence sample_jpg = "demo" & SLASH & "ext" & SLASH & "image" & SLASH & "assets" & SLASH & "sample_photo.jpg"
object ex_jpg = img_exif_file(sample_jpg)
check(sequence(ex_jpg) and length(ex_jpg) >= 12, "sample_photo.jpg has 12 EXIF fields")
check_eq(img_exif_get(ex_jpg, "orientation", 0), 6, "EXIF orientation = 6")
check_eq(img_exif_get(ex_jpg, "make", ""), "eu-image", "EXIF make")
check_eq(img_exif_get(ex_jpg, "model", ""), "SyntheticCam", "EXIF model")
check_eq(img_exif_get(ex_jpg, "software", ""), "eu-image-demo", "EXIF software")
check_eq(img_exif_get(ex_jpg, "datetime", ""), "2026:12:27 17:30:00", "EXIF datetime")
check_eq(img_exif_get(ex_jpg, "iso", 0), 200, "EXIF iso")
check_near(img_exif_get(ex_jpg, "fnumber", 0.0), 2.8, 1e-5, "EXIF fnumber")
check_near(img_exif_get(ex_jpg, "exposure_time", 0.0), 0.008, 1e-5, "EXIF exposure_time")
check_near(img_exif_get(ex_jpg, "focal_length", 0.0), 35.0, 1e-5, "EXIF focal_length")
check_near(img_exif_get(ex_jpg, "gps_lat", 0.0), -23.5505, 1e-4, "EXIF gps_lat")
check_near(img_exif_get(ex_jpg, "gps_lon", 0.0), -46.633333, 1e-3, "EXIF gps_lon")
check_near(img_exif_get(ex_jpg, "gps_alt", 0.0), 760.0, 1e-3, "EXIF gps_alt")
check_eq(img_exif_get(ex_jpg, "nonexistent", "fallback"), "fallback", "img_exif_get default")

-- Auto-orient vs raw load
atom raw_im = img_load(sample_jpg, 0)
atom ori_im = img_load(sample_jpg, 1)
check_eq(img_info(raw_im), {120, 160}, "auto_orient=0 keeps raw 120x160")
check_eq(img_info(ori_im), {160, 120}, "auto_orient=1 rotates 120x160 -> 160x120")

-- Strip EXIF & GPS automatically when saving
object stripped_jpg = img_save_mem(ori_im, IMG_FMT_JPEG, 90)
check(sequence(stripped_jpg), "save_mem JPEG")
check_eq(img_exif_mem(stripped_jpg), {}, "EXIF/GPS stripped on JPEG save_mem")
img_free(raw_im)
img_free(ori_im)

-- 2. WebP RIFF EXIF (both II and MM) & auto-orientations 1..8
atom asym = img_create(8, 4, {0, 0, 255, 255})
check_eq(img_set_pixel(asym, 0, 0, {255, 0, 0, 255}), 1, "asym TL red")
sequence webp_base = img_save_mem(asym, IMG_FMT_WEBP_LOSSLESS)
img_free(asym)

check_eq(img_exif_mem(webp_base), {}, "WebP without EXIF returns {}")

for ori = 1 to 8 do
	integer be = remainder(ori, 2) -- test both MM (odd) and II (even)
	sequence tiff = build_min_tiff(be, ori)
	sequence w_ex = append_webp_exif(webp_base, tiff)
	object parsed = img_exif_mem(w_ex)
	check_eq(img_exif_get(parsed, "orientation", 0), ori, sprintf("WebP EXIF ori=%d (be=%d)", {ori, be}))

	atom im_o = img_load_mem(w_ex, 1)
	check(im_o != 0, sprintf("WebP auto_orient=%d load", {ori}))
	if ori >= 5 then
		check_eq(img_info(im_o), {4, 8}, sprintf("ori=%d swaps dims 8x4->4x8", {ori}))
	else
		check_eq(img_info(im_o), {8, 4}, sprintf("ori=%d keeps dims 8x4", {ori}))
	end if

	-- Verify exact red pixel position for each orientation 1..8
	if ori = 1 then
		check_eq(img_get_pixel(im_o, 0, 0), {255, 0, 0, 255}, "ori=1 red at (0,0)")
	elsif ori = 2 then
		check_eq(img_get_pixel(im_o, 7, 0), {255, 0, 0, 255}, "ori=2 red at (7,0)")
	elsif ori = 3 then
		check_eq(img_get_pixel(im_o, 7, 3), {255, 0, 0, 255}, "ori=3 red at (7,3)")
	elsif ori = 4 then
		check_eq(img_get_pixel(im_o, 0, 3), {255, 0, 0, 255}, "ori=4 red at (0,3)")
	elsif ori = 5 then
		check_eq(img_get_pixel(im_o, 0, 0), {255, 0, 0, 255}, "ori=5 red at (0,0)")
	elsif ori = 6 then
		check_eq(img_get_pixel(im_o, 3, 0), {255, 0, 0, 255}, "ori=6 red at (3,0)")
	elsif ori = 7 then
		check_eq(img_get_pixel(im_o, 3, 7), {255, 0, 0, 255}, "ori=7 red at (3,7)")
	elsif ori = 8 then
		check_eq(img_get_pixel(im_o, 0, 7), {255, 0, 0, 255}, "ori=8 red at (0,7)")
	end if
	img_free(im_o)
end for

-- 3. Malformed / truncated EXIF & error handling
check_eq(img_exif_file("missing_exif_file_xyz.jpg"), -1, "exif_file missing returns -1")
check_eq(img_exif_mem({}), -1, "exif_mem empty returns -1")
check_eq(img_exif_get(-1, "orientation", 1), 1, "img_exif_get on -1 returns default")

sequence corrupt_tiff = {'I','I',#2A,0} & u32_bytes(8, 0) & {#FF, #FF, 0, 0}
sequence corrupt_webp = append_webp_exif(webp_base, corrupt_tiff)
check(sequence(img_exif_mem(corrupt_webp)), "corrupt IFD tag count handled safely")

-- 4. Radiance HDR (.hdr) ACES & Reinhard + extreme exponent guard
sequence sample_hdr = "demo" & SLASH & "ext" & SLASH & "image" & SLASH & "assets" & SLASH & "sample_hdr.hdr"
object hdr_pr = img_probe(sample_hdr)
check_eq(hdr_pr, {96, 48, 3, 1}, "probe .hdr reports is_hdr=1")

atom hdr_a = img_load_hdr(sample_hdr, 1.0, IMG_TONEMAP_ACES)
atom hdr_r = img_load_hdr(sample_hdr, 1.0, IMG_TONEMAP_REINHARD)
check(hdr_a != 0 and hdr_r != 0, "load_hdr ACES & Reinhard")
object sun_a = img_get_pixel(hdr_a, 72, 14)
check(sequence(sun_a) and sun_a[1] = 255 and sun_a[4] = 255, "HDR ACES sun white")
img_free(hdr_a)
img_free(hdr_r)

-- Synthetic extreme exponent HDR (255 exponent -> overflow guard)
sequence extreme_hdr = "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 1 +X 2\n" &
	{200, 150, 100, 130, 255, 255, 255, 255}
atom ext_im = img_load_hdr_mem(extreme_hdr, 1000.0, IMG_TONEMAP_ACES)
check(ext_im != 0, "extreme HDR + high exposure succeeds without NaN")
check_eq(img_get_pixel(ext_im, 1, 0), {255, 255, 255, 255}, "extreme HDR clamps cleanly to white")
img_free(ext_im)

check_eq(img_load_hdr_mem(extreme_hdr, 0.0, IMG_TONEMAP_ACES), 0, "HDR exposure<=0 rejected")
check_eq(img_load_hdr_mem(extreme_hdr, 1.0, 99), 0, "HDR invalid tonemap rejected")

printf(1, "t_image_exif_hdr: %d passed, %d failed\n", {g_pass, g_fail})
if g_fail > 0 then
	abort(1)
end if
