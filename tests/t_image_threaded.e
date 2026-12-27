-- Test suite: Parallel batch processing with std/thread.e,
-- EXIF sequences cross-thread / shared_freeze, and per-thread error isolation.

include std/filesys.e
include std/text.e
include std/thread.e
include ext/image/image.e

integer g_pass = 0
integer g_fail = 0

procedure check(integer cond, sequence msg)
	if cond then
		g_pass += 1
	else
		g_fail += 1
		printf(2, "FAIL [threaded]: %s\n", {msg})
	end if
end procedure

procedure check_eq(object got, object expected, sequence msg)
	if equal(got, expected) then
		g_pass += 1
	else
		g_fail += 1
		printf(2, "FAIL [threaded]: %s\n  got:      %s\n  expected: %s\n", {
			msg, sprint(got), sprint(expected)
		})
	end if
end procedure

function worker_process(object job)
	integer idx = job[1]
	sequence src_path = job[2]
	atom ch = job[3]

	-- Odd workers intentionally trigger an error to verify TLS error isolation
	img_clear_error()
	if remainder(idx, 2) = 1 then
		atom bad = img_create(0, 10)
		sequence err = img_last_error()
		if bad != 0 or length(err) = 0 then
			return {0, idx, "expected TLS error"}
		end if
	else
		if length(img_last_error()) != 0 then
			return {0, idx, "unexpected dirty TLS error"}
		end if
	end if

	object exif = img_exif_file(src_path)
	atom im = img_load(src_path)
	if im = 0 then
		return {0, idx, img_last_error()}
	end if
	atom thumb = img_thumbnail(im, 48, 48, 0)
	img_free(im)
	if thumb = 0 then
		return {0, idx, img_last_error()}
	end if
	object webp = img_save_mem(thumb, IMG_FMT_WEBP, 80)
	sequence dims = img_info(thumb)
	img_free(thumb)
	if atom(webp) then
		return {0, idx, img_last_error()}
	end if

	chan_send(ch, {idx, exif, dims, length(webp)})
	return {1, idx, dims, length(webp)}
end function

function worker_read_frozen(atom frozen_exif, atom shared_ro_im)
	object exif = shared_get(frozen_exif)
	integer ori = img_exif_get(exif, "orientation", 0)
	atom copy_im = img_rotate_90(shared_ro_im, 0)
	if copy_im = 0 then
		return {0, ori, {}}
	end if
	sequence dims = img_info(copy_im)
	img_free(copy_im)
	return {1, ori, dims}
end function

-- 1. Parallel pool_map + channel EXIF delivery + TLS error isolation
sequence sample_jpg = "demo" & SLASH & "ext" & SLASH & "image" & SLASH & "assets" & SLASH & "sample_photo.jpg"
atom ch = chan_create(16)
sequence jobs = {}
for i = 1 to 8 do
	jobs = append(jobs, {i, sample_jpg, ch})
end for

img_clear_error()
sequence pool = pool_create(4)
sequence results = pool_map(pool, routine_id("worker_process"), jobs)
pool_shutdown(pool)
chan_close(ch)

check_eq(img_last_error(), "", "main thread error unaffected by odd worker errors")
check_eq(length(results), 8, "all 8 pool jobs returned")
for i = 1 to length(results) do
	check_eq(results[i][1], 1, sprintf("worker %d succeeded", {i}))
	check_eq(results[i][3], {48, 36}, sprintf("worker %d thumb dims 48x36", {i}))
	check(results[i][4] > 50, sprintf("worker %d encoded WebP", {i}))
end for

integer recv_cnt = 0
while 1 do
	sequence ev = chan_try_recv(ch)
	if ev[1] != CHAN_OK then
		exit
	end if
	recv_cnt += 1
	sequence msg = ev[2]
	check_eq(img_exif_get(msg[2], "make", ""), "eu-image", "EXIF sequence valid over chan_send")
end while
check_eq(recv_cnt, 8, "received all 8 channel EXIF events")
chan_destroy(ch)

-- 2. shared_freeze EXIF + concurrent in_place=0 fan-out from read-only source handle
object main_exif = img_exif_file(sample_jpg)
atom frozen_exif = shared_create(main_exif)
shared_freeze(frozen_exif)

atom ro_src = img_create(20, 10, {50, 100, 150, 255})
sequence threads = {}
for i = 1 to 4 do
	threads = append(threads, thread_create(routine_id("worker_read_frozen"), {frozen_exif, ro_src}, 1))
end for
for i = 1 to 4 do
	sequence jr = thread_join(threads[i])
	check_eq(jr[1], JOIN_OK, sprintf("fan-out thread %d join OK", {i}))
	check_eq(jr[2], {1, 6, {10, 20}}, sprintf("fan-out thread %d result", {i}))
end for

check_eq(img_info(ro_src), {20, 10}, "read-only source handle intact after parallel in_place=0")
img_free(ro_src)
shared_destroy(frozen_exif)

printf(1, "t_image_threaded: %d passed, %d failed\n", {g_pass, g_fail})
if g_fail > 0 then
	abort(1)
end if
