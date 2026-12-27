-- Demo 04: Parallel Batch Pipeline with std/thread.e (pool_*, chan_*, cancel_token)
-- ============================================================================
-- Shows how to combine `eu-image` with `std/thread.e` for multi-core image
-- processing without any wrapper-specific threading glue:
--   * Each worker owns its own image handles (`img_load` / `img_fit_cover` / `img_free`)
--   * `img_last_error()` is thread-local (safe across workers)
--   * `img_exif_file()` returns pure sequences, safe to send through `chan_send()`
--   * `cancel_token` allows cooperative early cancellation of queued jobs
--
-- Run from the repository or Bundle root:
--   eui demo/ext/image/04_threaded_batch.ex

include std/filesys.e
include std/thread.e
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

-- Worker callback executed in parallel on `pool` threads.
-- Must be a 1-argument function when used with `pool_map()`.
function process_job(object job)
	sequence src_path = job[1]
	sequence dst_path = job[2]
	integer target_w = job[3]
	integer target_h = job[4]
	atom progress_ch = job[5]
	sequence tok = job[6]

	-- Check cooperative cancellation before doing I/O or decoding
	if cancel_is_set(tok) then
		return {0, dst_path, "cancelled"}
	end if

	-- EXIF sequence is pure Euphoria data, safe to inspect and forward across threads
	object exif = img_exif_file(src_path)
	atom im = img_load(src_path)
	if im = 0 then
		sequence err = img_last_error()
		chan_send(progress_ch, {0, dst_path, err})
		return {0, dst_path, err}
	end if

	-- Resize + center-crop in place, save, and free the worker-owned handle
	img_fit_cover(im, target_w, target_h)
	integer ok = img_save(im, dst_path, 85)
	img_free(im)
	if ok = 0 then
		sequence err = img_last_error()
		chan_send(progress_ch, {0, dst_path, err})
		return {0, dst_path, err}
	end if

	sequence summary = {1, dst_path, img_exif_get(exif, "orientation", 1)}
	chan_send(progress_ch, summary)
	return summary
end function

sequence base_dir = script_dir()
sequence assets_dir = base_dir & SLASH & "assets"
sequence out_dir = base_dir & SLASH & "out"
create_directory(out_dir)

-- Create a bounded progress channel and a cooperative cancellation token
atom progress_ch = chan_create(16)
sequence tok = cancel_create()

sequence jobs = {
	{assets_dir & SLASH & "sample_photo.jpg", out_dir & SLASH & "04_thumb_64.webp",  64, 64,  progress_ch, tok},
	{assets_dir & SLASH & "sample_photo.jpg", out_dir & SLASH & "04_thumb_128.webp", 128, 128, progress_ch, tok},
	{assets_dir & SLASH & "sample_badge.png", out_dir & SLASH & "04_badge_32.webp",  32, 32,  progress_ch, tok},
	{assets_dir & SLASH & "sample_badge.png", out_dir & SLASH & "04_badge_96.png",   96, 96,  progress_ch, tok}
}

-- Fan out all jobs across 4 OS worker threads, wait for completion, then shut down
sequence pool = pool_create(4)
sequence results = pool_map(pool, routine_id("process_job"), jobs)
pool_shutdown(pool)
chan_close(progress_ch)

integer ok_count = 0
for i = 1 to length(results) do
	sequence res = results[i]
	if res[1] = 1 then
		ok_count += 1
		printf(1, "[OK] %s (source EXIF orientation=%d)\n", {res[2], res[3]})
	else
		printf(2, "[ERR] %s: %s\n", {res[2], res[3]})
	end if
end for

-- Non-blocking drain of progress channel (`chan_try_recv` returns `{status, val}`)
integer events = 0
while 1 do
	sequence ev = chan_try_recv(progress_ch)
	if ev[1] != CHAN_OK then
		exit
	end if
	events += 1
end while

chan_destroy(progress_ch)
cancel_destroy(tok)
printf(1, "Demo 04 complete: %d/%d jobs succeeded (%d channel events)\n", {ok_count, length(jobs), events})
