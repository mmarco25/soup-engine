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

## Remaining commits

### 2 of 6 — pipeline: band skipping + CFA phase

- Find the band walk in `src/engine/pipeline.c`. **Verify** how bands are sized and
  indexed before deciding anything — do not assume.
- Skip bands entirely above `top` **without developing**; develop the band holding
  `top` but drop rows above it; stop immediately at the band holding `top + height`.
- Update `cfa_phase` (derived today from the crop origin in `src/engine/cr2.c`) to
  follow the window's `top`, or the first rows demosaic with the wrong channel
  order — a colour fringe at the top edge that nothing else catches.
- No new buffers. If the walk cannot skip without one, stop and report.

### 3 of 6 — dimensions agree in three places

SOF height (from `se_jpeg_begin(&enc, w, height, q, …)`), Exif `PixelYDimension`,
and any preview/thumbnail the path writes. All three in the same commit — the
X-Pro1 diptych shipped a file whose SOF and Exif disagreed and the result displays
cropped in one viewer and full in another.

### 4 of 6 — host first

- `filmdev develop --aspect <id> [--offset N]` in `src/host/main.c`.
- Selftest case: synthetic frame with a burned-in row counter, cropped, decoded —
  assert reported dimensions, first row == source row `top`, last row == `top+height-1`.
- Keep the CI job (`make -C src && ./src/filmdev selftest`) green.

### 5 of 6 — UI and persistence

- One `ASPECT` row beside the resolution row; values from the table; stored in
  `se_uistate`; default **OFF** so an unmodified card behaves exactly as today.

### 6 of 6 — payload build and size report

- `make -C src arm` before and after; report the text-size delta.
- Budget: 150–250 B expected. **Stop and report if it exceeds 400 B** rather than
  shipping past the headroom (~916 B under a 70 KiB ceiling on the current tree).
- Update `doc/` with what shipped.

## Build environment (this machine)

- Host: `make -C src` → `./src/filmdev`; `make -C src test` for the suite.
- Payload: `src/ml/payload/Makefile` builds `soupeng.bin`; `make -C src payload`
  then runs `tools/patch-film.py`, which needs Magic Lantern's stock 2012
  `autoexec.bin` at `vendor/magiclantern-5Dc/autoexec.bin` (221,184 B, `gaonisoy`
  marker). It is **not** in the repo, so packaging stops there by design.
- Fedora cross tools: `arm-none-eabi-gcc-cs` 15.2.0, `arm-none-eabi-binutils-cs` 2.45.

## Git note

This clone had no identity; it is set repo-locally to `Marco Marcarelli
<204718704+mmarco25@users.noreply.github.com>`. A fresh clone needs the same or
commits are refused.