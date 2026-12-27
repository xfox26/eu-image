# eu-image — Threading & Concurrency Guide

## Thread-Safety Contract

- **Independent handles per thread:** each `atom im` image handle owns an isolated C `uint8_t *` RGBA8 buffer with zero hidden global mutable image state. Different threads can load, resize, filter, and encode different image handles concurrently with zero locks.
- **Do not mutate the same handle concurrently:** never pass the same mutable `im` handle to two threads writing pixels or running `in_place = 1` transforms simultaneously without external synchronization. If multiple workers need to derive variants from one source image, either call `img_clone(src)` or pass `in_place = 0` while `src` is read-only.
- **Per-thread error state:** `img_last_error()` and `img_clear_error()` use thread-local storage (`_Thread_local` on POSIX/Linux; native Win32 `TlsAlloc`/`TlsGetValue`/`TlsSetValue` + `DllMain(DLL_THREAD_DETACH)` on Windows, zero `libwinpthread-1.dll` dependency). Errors on one worker never overwrite or leak into another thread.
- **Atomic dimension limits:** `img_set_max_dimensions()` and `img_get_max_dimensions()` use C11 relaxed atomics. Configure limits once before launching worker pools when possible.
- **Pure Euphoria EXIF sequences:** `img_exif_file()` and `img_exif_mem()` return plain `{{key, val}, ...}` sequences (no `std/map.e` handles), making them natively safe across `thread_create()`, `chan_send()`, and `shared_freeze()`.
- **Shared library loading:** `loader.e` initializes `euimage_dll` and binds all `C_EUIMG_*` constants at module load time on the main thread (automatically inherited by `thread_create()` snapshots) and never calls `SetDllDirectoryW`.

## Recommended Patterns with `std/thread.e`

For parallel batch image processing (resizing, format conversion, thumbnail generation), combine `std/thread.e`'s `pool_create()` / `pool_map()`, bounded `chan_*` pipelines, and `cancel_token`:

```euphoria
include std/thread.e
include ext/image/image.e

function worker_resize(object job)
	sequence src_path = job[1]
	sequence dst_path = job[2]
	integer ok = img_make_thumbnail(src_path, dst_path, 512, 512, 85)
	if not ok then
		return {0, img_last_error()}
	end if
	return {1, dst_path}
end function

sequence jobs = {
	{"in_1.png", "out_1.webp"},
	{"in_2.png", "out_2.webp"}
}
sequence pool = pool_create(4)
sequence results = pool_map(pool, routine_id("worker_resize"), jobs)
pool_shutdown(pool)
```

See [demo/ext/image/04_threaded_batch.ex](../../../demo/ext/image/04_threaded_batch.ex) for a complete runnable batch pipeline using `pool_*`, `chan_*`, and `cancel_token`.

## Platform Notes

- **Linux (`linux-x64`, `linux-x86`, `linux-arm64`, `linux-arm`):** `libeuimage.so` exports only `euimg_*` symbols (version script + `--exclude-libs,ALL`), links only against `libc` and `libm` (`GLIBC <= 2.36`), and passes TSan (`setarch x86_64 -R`) and ASan/UBSan/LSan checks.
- **Windows (`windows-x64`, `windows-x86`):** `euimage.dll` links with `-static-libgcc -Wl,--kill-at` (depends only on `KERNEL32.dll` and `msvcrt.dll`). On 32-bit Windows, `loader.e` automatically prepends `'+'` for `cdecl` symbols (`[EINS-002]`).
