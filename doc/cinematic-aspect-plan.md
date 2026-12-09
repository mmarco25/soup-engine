# Cinematic aspect ratio — implementation plan and hand-off

Branch: **`cinematic-aspect-ratio`** (based on `master`). Repo: `mmarco25/soup-engine`.

This file is the restart point. If a session begins cold, read this and `doc/half-frame-payload.md`, then continue at the lowest unfinished commit below.

## Goal

Cinematic aspect ratios on the 5D Classic, applied to the **full sensor width**.
Crop rows only. No diptych, no column split, no resampler, no horizontal
desqueeze.

## Decisions already taken (do not relitigate)

- **Ratios:** OFF (native 3:2) is the default; then 2.39, 2.20, 2.00, 1.85, 1.66.
- **Offset:** hardcoded to 0 (centred) at every UI call site, but retained in the
  window function's signature so the maths stays ready for a bias setting.
- **Never touch:** any half-frame branch logic or `filmHF.c`; width handling;
  column counts. The HF work lives on `5d-half-frame` and stays there.

## Commit 1 of 6 — DONE (`17efe6f`)

`src/engine/aspect.c`, `src/engine/aspect.h`.

- `se_aspect_window_of(int source_w, int source_h, int ratio_id, int offset, se_aspect_window *out)`
  → 0 on success, -1 on a bad id or unusable dimensions (caller falls back to OFF).
- `height = round(source_w * den / num)` forced even; `top = (source_h - height)/2 + offset`, clamped so the window stays inside the frame.
- Also present: `se_aspect_valid`, `se_aspect_name` ("2.39:1" …), `se_aspect_ratio` (num/den).
- Verified on 4368×2912: OFF 0/2912, 2.39 542/1828, 2.20 464/1984, 2.00 364/2184,
  1.85 276/2360, 1.66 141/2630; offset plumbing and clamping at both edges; all
  heights even; zero-width rejected.

## Commit 2 of 6 — DONE (`5db4513`)

`src/engine/pipeline.h` (the window field), `src/engine/pipeline.c` (the walk).

- `se_dev_opts.aspect` is the window **in active rows** (the space
  `se_cr2_info::active_height` and `se_aspect_window_of()` both use).
  `height <= 0` means the full frame, which is what `se_dev_opts_default()`
  leaves — so every existing caller keeps native 3:2 and needs no edit.
- `se_develop` maps it into output rows (`out_top = top / scale`, the end
  rounded **up**, so a binned mode never drops a window row) and walks bands on
  the frame's own 8-row grid: the first band is the one holding `top`, bands
  above are never entered, rows above `top` inside that band are demosaiced but
  never graded or written, and the walk stops at the window's last row.
- An unusable window (empty, negative top, taller than the frame) is **ignored,
  not clamped**: native 3:2 beats a crop that silently starts in the wrong
  place, the same rule `se_aspect_window_of()` follows with its -1.
- **The phase needed no code change, and that is the finding worth keeping.** It
  is derived from the band's own first active row (`info->crop_top + ay_lo`), so
  it follows the window by construction — and with an 8-aligned grid it cannot
  even flip, because a band start is always a multiple of 8. `info->cfa_phase`
  is the phase of the *frame's* first row and is only ever printed by the host;
  feeding it to the demosaic swaps R and B across the whole window (measured on
  a 1.66 window with an odd top row: 2630 of 2630 rows differ, not just a top
  edge). That negative control is not in the tree.
- **Rejected alternative, measured:** starting the walk at the window's own top
  row instead of on the frame grid. Also pixel-identical, and reads 5 fewer raw
  rows — but it moves every band boundary in the frame for 0.1% of the work, and
  it is the arrangement under which the phase *does* need the formula to be
  exactly right. Not worth it.

Numbers, on `~/kDrive/Camera/100EOS5D/IMG_1485.CR2` (4368×2912 active; the repo
has no `samples/`, so use a real CR2 from that folder), compared row for row
against a full-frame render of the same file:

- 2.39:1 (top 542 h 1828) → pixel-identical to rows 542…2369 of the full frame
  at scale 1, 2 and 4. 1.66:1 (top 141, odd) → identical, which is the phase case.
- Windows `0:100` and `2500:400` → identical to those rows. Unusable windows
  (top 2900 h 100, top -5, top 2912) → the whole frame, identical to it.
- OFF → byte-identical output (plain, portra, PPM, half size) and `selftest` green.
- **No new buffers:** arena peak identical with and without a window.
- 2.39 reads 1838 of 2954 raw rows and develops in 0.30 s, against 2912 rows and
  0.46 s for the whole frame.
- Payload `soupeng.bin` 70,764 → **70,988 B** (+224; the ceiling is 71,680).
- **Still short through the encoder:** `se_jpeg_begin()` is told the full height
  in this commit, so a windowed JPEG has SOF and Exif saying 2912 rows while
  1828 arrive and a decoder pads the rest grey (measured with PIL). That is
  commit 3, which is why it exists — and why the window is not reachable from
  any caller yet.

How that was verified, since the harness is scratch and does not survive:
compile the engine sources into a small host program that (a) decodes a CR2,
(b) fills `se_dev_opts.aspect` from `se_aspect_window_of()`, (c) sets
`opts.rows` to a sink that writes a PPM and counts rows, and (d) serves the raw
rows through `read_rows` instead of `src.mem`, logging the row range it is
asked for. Compare the PPM against the same rows of `filmdev develop <cr2> -o
out.ppm`. Commit 4 turns this into a selftest case.

## Remaining commits

### 3 of 6 — dimensions agree in three places

- **The live one is the SOF height.** `se_jpeg_begin(jpg, aw, ah, …)` in
  `se_develop` still receives the full-frame height and must receive the
  window's output height. The Exif `PixelYDimension` (0xa003) is written from
  the same argument inside `build_exif()`, so it follows for free — which is why
  this is one commit: they cannot be made to disagree, but they can both be wrong.
- Then audit the remaining dimension sites: `se_develop_out_size()` still
  reports the full frame (the host prints it, and sizes a PPM header with it),
  and the preview/thumbnail path writes whatever it writes.
- Test: a windowed JPEG decodes to the window's dimensions, with SOF and Exif
  agreeing — the X-Pro1 diptych shipped a file whose SOF and Exif disagreed and
  the result displays cropped in one viewer and full in another.

### 4 of 6 — host first

- `filmdev develop --aspect <id> [--offset N]` in `src/host/main.c`.
- Selftest case: synthetic frame with a burned-in row counter, cropped, decoded —
  assert reported dimensions, first row == source row `top`, last row == `top+height-1`.
- Keep the CI job (`make -C src && ./src/filmdev selftest`) green.

### 5 of 6 — UI and persistence

- One `ASPECT` row beside the resolution row; values from the table; stored in
  `se_uistate`; default **OFF** so an unmodified card behaves exactly as today.
- **Trap:** the payload link lists its objects explicitly
  (`ENGINE_SRC` in `src/ml/payload/Makefile`) and does **not** carry
  `aspect.c`. The moment `film.c` calls `se_aspect_window_of()` the payload
  fails to link (`undefined symbols`, which that Makefile checks for by name).
  Add `aspect.c` there in the same commit.

### 6 of 6 — payload build and size report

- `make -C src arm` before and after; report the text-size delta. Note that
  `make arm` sums *all* engine objects, so it counts commit 1's `aspect.c` too:
  it went 61,793 → 62,464 B (+671) across commits 1 and 2, while the linked
  payload grew only 224 B because `--gc-sections` drops what nothing calls.
  `soupeng.bin` is the number the budget is about.
- Budget: 150–250 B expected. **Stop and report if it exceeds 400 B** rather than
  shipping past the headroom (~692 B left under a 70 KiB ceiling on the current
  tree).
- Update `doc/` with what shipped.

## Build environment (this machine)

- Host: `make -C src` → `./src/filmdev`; `make -C src test` for the suite.
- Payload: `src/ml/payload/Makefile` builds `soupeng.bin`; `make -C src payload`
  then runs `tools/patch-film.py`, which needs Magic Lantern's stock 2012
  `autoexec.bin` at `vendor/magiclantern-5Dc/autoexec.bin` (221,184 B, `gaonisoy`
  marker). It is **not** in the repo, so packaging stops there by design.
- Fedora cross tools: `arm-none-eabi-gcc-cs` 15.2.0, `arm-none-eabi-binutils-cs` 2.45.
- **No sanitiser and no valgrind on this box.** `libasan.so.8` and `libubsan.so.8`
  are missing and there is no clang or valgrind, so the ASan/UBSan half of
  `make test-full` cannot run here (the CI job does not use it either). What is
  available: `selftest`, and a row-for-row comparison of a windowed render
  against the same rows of a full-frame render, which is what commit 2 used.
- Build artifacts are tracked in this repo (`.o`, `.d`, `filmdev`,
  `soupeng.bin`), so a commit that rebuilds them includes them, as the previous
  commits on this branch did. There is no `.gitignore`; a cleanup that removes
  them is a separate decision, not part of this plan.

## Git note

This clone had no identity; it is set repo-locally to `Marco Marcarelli
<204718704+mmarco25@users.noreply.github.com>`. A fresh clone needs the same or
commits are refused.
