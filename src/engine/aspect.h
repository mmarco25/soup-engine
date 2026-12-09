/*
 * aspect.h - the framing window, and nothing else.
 *
 * A cinematic ratio on this camera keeps the FULL sensor width and drops rows.
 * Nothing here touches width, columns, demosaic geometry or the encoder's
 * horizontal behaviour: a ratio is a (top, height) pair, and the band walk
 * spends no work on the rows outside it.
 *
 * Kept pure on purpose. No globals, no settings, no encoder state: given the
 * source dimensions, a ratio id and a vertical offset, it returns the window.
 * The UI picks the ratio, the pipeline applies the window, and the tests can
 * exhaust the arithmetic without a camera or a cr2.
 */
#ifndef SE_ASPECT_H
#define SE_ASPECT_H

enum {
    SE_ASPECT_OFF  = 0,   /* native 3:2, no crop - the shipping default    */
    SE_ASPECT_2_39 = 1,   /* CinemaScope / anamorphic widescreen           */
    SE_ASPECT_2_20 = 2,   /* 70mm / Super Panavision                       */
    SE_ASPECT_2_00 = 3,   /* Univisium / modern streaming                  */
    SE_ASPECT_1_85 = 4,   /* Academy Flat / standard theatrical            */
    SE_ASPECT_1_66 = 5,   /* European Paramount                            */
    SE_ASPECT_COUNT
};

typedef struct {
    int top;              /* first source row in the window                */
    int height;           /* rows kept, always even                        */
} se_aspect_window;

/* 0 = not a ratio we ship. */
int se_aspect_valid(int ratio_id);

/* Label for the UI row; never NULL for a valid id. */
const char *se_aspect_name(int ratio_id);

/* Ratio as num/den ("2.39:1" -> 239/100). Returns 0 for SE_ASPECT_OFF, which
 * has no ratio of its own: it is whatever the sensor gives. */
int se_aspect_ratio(int ratio_id, int *num, int *den);

/* Fill *out with the window for this frame.
 *
 * height = round(source_w / ratio), forced even because the demosaic and the
 * grade both walk rows in pairs; top = (source_h - height) / 2 + offset, then
 * clamped so the window stays inside the frame.
 *
 * Returns 0, or -1 if the id is unknown or the arguments are unusable
 * (non-positive dimensions, or a ratio taller than the sensor). A caller that
 * gets -1 should fall back to SE_ASPECT_OFF, not to a half-computed window.
 */
int se_aspect_window_of(int source_w, int source_h, int ratio_id, int offset,
                        se_aspect_window *out);

#endif