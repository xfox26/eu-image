-- Demo 03: Read-Only EXIF Inspection, Privacy Strip, and HDR Tone Mapping
--
-- Run from repo root:
--   eui demo/ext/image/03_exif_and_hdr.ex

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

-- 1. Read-only EXIF metadata as pure {{key, val}, ...} pairs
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
printf(1, "Helper lookup: camera=%s %s, orientation=%d, ISO=%d\n", {
	img_exif_get(exif, "make", "unknown"),
	img_exif_get(exif, "model", "unknown"),
	img_exif_get(exif, "orientation", 1),
	img_exif_get(exif, "iso", 0)
})

-- 2. Saving automatically strips EXIF & GPS metadata
sequence clean_jpg = out_dir & SLASH & "03_stripped.jpg"
img_convert(jpg_path, clean_jpg, 90)
object stripped_exif = img_exif_file(clean_jpg)
printf(1, "After img_convert() -> EXIF entry count = %d (GPS/EXIF stripped)\n", {length(stripped_exif)})

-- 3. Radiance HDR (.hdr) with ACES vs Reinhard tone mapping
sequence hdr_path = assets_dir & SLASH & "sample_hdr.hdr"
atom hdr_aces = img_load_hdr(hdr_path, 1.0, IMG_TONEMAP_ACES)
atom hdr_rein = img_load_hdr(hdr_path, 1.0, IMG_TONEMAP_REINHARD)
if hdr_aces = 0 or hdr_rein = 0 then
	printf(2, "HDR load failed: %s\n", {img_last_error()})
	abort(1)
end if
img_save(hdr_aces, out_dir & SLASH & "03_hdr_aces.png")
img_save(hdr_rein, out_dir & SLASH & "03_hdr_reinhard.png")
printf(1, "HDR sun pixel ACES=", {})
print(1, img_get_pixel(hdr_aces, 72, 14))
printf(1, " vs Reinhard=", {})
print(1, img_get_pixel(hdr_rein, 72, 14))
puts(1, "\n")

img_free(hdr_aces)
img_free(hdr_rein)
puts(1, "Demo 03 complete -> demo/ext/image/out/03_*.{jpg,png}\n")
