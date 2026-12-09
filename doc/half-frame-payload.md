# The half-frame payload (`filmHF.c`)

Branch `5d-half-frame`. Facts below are read from the source at the line numbers
given; anything not yet traced is listed as an open question at the end rather
than guessed at.

## What the payload is

The soup engine is a freestanding ARM blob loaded on demand by Magic Lantern,
not a Magic Lantern module. `tools/patch-film.py` chains `se_boot_init` into
ML's init task and splices `se_boot_key` into the GUI task's event path;
nothing else of ML's is involved.

Entry points, from the file header:

| Entry | Role |
| --- | --- |
| `se_boot_init` | starts our two tasks, then tail-calls ML's own init |
| `se_watch` | the watcher: scans for new raws and develops them |
| `se_screen` | the interface, painted straight onto the panel |
| `se_key` | every button, offered to us before Canon sees it |

**The watcher polls the card; it does not hook Canon's capture path.** The
header records why: an earlier build that read EDMAC registers around a capture
made the camera throw Err and lose the shot. A directory scan every couple of
seconds costs time and cannot disturb a capture. That decision should not be
revisited casually — it is the difference between a working payload and one
that eats photographs.

The screen is drawn by us, not from inside ML's menu redraw. TRASH opens it,
we light the panel, we own the palette, and ML's menu never opens because we
take that button. Earlier designs installed display callbacks into every ML
menu entry; that approach could not stop ML drawing its chrome around ours, the
wheel cycling ML's tabs underneath, or the menu flashing up before the film
selector.

## The diptych geometry

The half-frame pair is cropped **by columns**, not by rows. Each shot keeps a
slice of the frame and the two slices are placed side by side.

- `sub_w = width` — the pre-cropped width per shot: **620 px in HALF**,
  **1240 px in FULL** (`filmHF.c:2342`).
- The white divider between the halves is **proportional**, not a constant:
  `div_w = L->ow * 8 / 1248` (`filmHF.c:2343`) — 8 px at the shipped width, so
  it stays visually the same thickness if the output width changes.
- Shot 1 writes its cropped, graded rows to **`SHOT1.TMP` on the card**
  (`filmHF.c:2346`), hashing as it goes.
- Shot 2 reads those rows back at `read_offset = y_row * sub_w * 3`
  (`filmHF.c:2364`), writes the divider, then appends its own crop
  (`filmHF.c:2358`).

Mode control is two globals: `g_hf_mode_enabled` and `g_hf_state`, where state
**0 = shot 1** and anything else = shot 2.

## Constraints that any new geometry inherits

1. **2496 px is a hard ceiling per row.** The staging buffers are
   `uint8_t left_buf[2496 * 3]` and `uint8_t hf_row[2496 * 3]`
   (`filmHF.c:2359-2360`). 2496 is the FULL frame width, so the buffers are
   already sized for the widest stock geometry — anything wider needs either
   grown buffers or a different staging path.
2. **The encoder width is committed before the first row.** Rows stream out
   through `se_jpeg_write_rows(L->enc, row, 1)`, and `enc_w = sub_w` is set at
   shot 1 (`filmHF.c:2568`). Whatever aspect a pair has must therefore be
   decided at shot 1 — a width discovered later cannot be written into an
   already-started scanline stream.
3. **Shot 2 must reuse shot 1's width, not recompute it.** If the two halves
   derive `sub_w` independently and anything changes between the shots (setting
   wheel, mode, battery), the pair is mismatched and the JPEG width disagrees
   with the rows actually written.

## Carrying it to a kinetic aspect ratio

The cheap shape, given the above: compute the geometry **once, at shot 1**,
store it beside the state word, and have shot 2 read that stored value. The
divider already scales itself, so it needs no change. Per-pair variation is a
parameter; per-shot variation means shot 1 commits the *combined* geometry and
shot 2 crops to the remainder. A ratio that changes *within* a frame is not
expressible in this encoder — the width is fixed at the first scanline — and
would need whole-image buffering instead of row streaming.

## Open questions (not yet traced)

- Where `sub_w` is finally clamped against the buffer ceiling, and what happens
  today if a geometry asks for more than 2496 px.
- Whether `SHOT1.TMP` is deleted on every path, including an abandoned pair —
  the read-back in shot 2 is the only consumer.
- How the output width recorded in the JPEG's SOF and in the Exif tags is kept
  consistent with a per-pair width (the X-Pro1 work showed what happens when
  those two disagree: a file that displays correctly in one viewer and wrongly
  in another).