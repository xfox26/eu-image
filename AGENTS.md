# AGENTS.md — `eu-image`

## Project Overview
- **Package:** `eu-image` (official self-contained image processing extension for the **Threaded Euphoria Bundle**)
- **Underlying C Libraries:** `stb` (`stb_image`, `stb_image_write`, `stb_image_resize2` — Public Domain / MIT) + Google `libwebp` (BSD-3-Clause) + pure-C99 read-only EXIF parser (`c_src/euimage_exif.c`)
- **Single Native Binary:** `lib/libeuimage.so` (Linux) / `lib/euimage.dll` (Windows) exporting **only `euimg_*` symbols**
- **Targets:** `linux-x64`, `linux-x86`, `linux-arm64`, `linux-arm`, `windows-x64`, `windows-x86`

## Shared Ecosystem Hub (READ FIRST)
Before starting any phase, read `/home/doug/eu-ecosystem/`:
- `SPEC_BUNDLE.md` — package layout (`lib/`, `include/ext/image/`, `demo/ext/image/`, `docs/ext/image/`), archive naming, `linux-arm`, `refresh-bundle.yml`
- `SPEC_API_STYLE.md` — 2-layer API, `snake_case`, zero structs/pointers in Layer 1, thread-local errors
- `LOADER_TEMPLATE.e` — zero-config shared-library loader (never `SetDllDirectoryW`, `object env_eudir = getenv("EUDIR")`, `dlerror()`, `c_sym()`)
- `DOCS_TEMPLATE.md` & `gen_ext_docs.py` — `--**` Markdown docstrings -> `docs/ext/image/{README,API,THREADING}.md`
- `CI_MATRIX.md` & `INSIGHTS_SHARED.md` — MinGW `-static-libgcc`, TSan/ASan, WSL2 3.8 GiB RAM limit (`-j2`), `[EINS-002]` (`'+'` prefix on Win32 `cdecl`), `[EINS-011]` (`EU_C_PTR`/`EU_C_SIZE_T`), `[EINS-013]` (native Win32 TLS `TlsAlloc`/`DllMain` instead of `_Thread_local` to avoid `libwinpthread-1.dll` on MinGW `posix`)
- `BUGS_AND_RISKS.md` — track `[RISK-070..074]`

## Project-Specific Design Rules (Locked)
1. **Namespace:** `namespace img` in `include/ext/image/image.e` (avoids colliding with `std/image.e`, which is scheduled for future deprecation).
2. **`in_place = 1` Default & `atom` Return:** all transform routines (`img_crop`, `img_resize`, `img_thumbnail`, `img_fit_cover`, `img_rotate*`, `img_flip*`, `img_grayscale`, `img_blur`, `img_brightness_contrast`) accept optional `integer in_place = 1` as their last parameter and return **`atom`** (`handle` on success — same handle when `in_place = 1`, new handle when `in_place = 0` — or `0` on error, keeping original `img` intact).
3. **Coordinates:** `0`-based (`0 .. w-1`, `0 .. h-1`) everywhere.
4. **EXIF:** `img_exif_file()` / `img_exif_mem()` return a pure Euphoria `sequence` of `{{key, val}, ...}` pairs (`{}` if none, `-1` on error) + `img_exif_get()` — natively safe across `thread_create()` / `chan_send()` / `shared_freeze()`.
5. **No `image_threaded.e`:** concurrency integration belongs in `demo/ext/image/04_threaded_batch.ex` and `docs/ext/image/THREADING.md` using `std/thread.e` directly.
6. **Modern Euphoria style:** call functions directly without dummy `{} = func(...)` discards; use `allocate_string(s)` + explicit `free(p)` in FFI wrappers.
7. **C Symbol Isolation & `glibc <= 2.36`:**
   - Linux `release.yml` MUST build all 4 Linux targets inside `debian:bookworm` and verify `readelf --version-info` <= `GLIBC_2.36`.
   - Use version script `c_src/euimage.map` (`-Wl,--version-script` + `-Wl,--exclude-libs,ALL`) on Linux and `__declspec(dllexport)` on Windows; CI must verify zero leaked `stbi_*`/`stbir_*`/`WebP*`/`VP8*` symbols and zero `libgcc`/`libwinpthread` DLL deps.
   - Use Win32 `TlsAlloc`/`DllMain` (`[EINS-013]`) for `euimg_last_error()` on Windows, and `_wfopen` (UTF-8 -> UTF-16) for Windows file paths.

## Rules & Toolchain
- Git identity: `Douglas Pereira <xfox26@gmail.com>`.
- Remote `origin` on `https://github.com/xfox26/eu-image.git` (branch `main`). **ALWAYS `git push` immediately after every commit.**
- Execute strictly **one phase at a time** following `/home/doug/eu-ecosystem/prompts/08_eu_image.md`. Present a concise plan and wait for approval before starting each phase.
- Toolchain: `threaded_euphoria` `v4.2.0-threaded.10+` (`eui`, `euc`, `eutest` on `PATH` and `/home/doug/threadEU/source/build-linux-x64/`).
- Always pass `-batch </dev/null` when running Windows `.exe` binaries under WSL2 interop (and relative paths only).
- Cap parallel builds at `-j2` (WSL2 ~3.8 GiB RAM + 1 GiB swap).
- Update `/home/doug/eu-ecosystem/STATUS.md` and `ECOSYSTEM_STATE.json` after each milestone (local commit only in `eu-ecosystem`, never push).
