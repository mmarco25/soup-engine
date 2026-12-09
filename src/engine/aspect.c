/*
 * aspect.c - the framing window.
 *
 * See aspect.h for the contract. This file is deliberately small and holds no
 * state: every value it needs arrives as an argument, every value it produces
 * leaves through *out. That is what makes it testable without a camera.
 */
#include "aspect.h"

static const struct { int num, den; const char *name; } RATIOS[SE_ASPECT_COUNT] = {
    { 0,   0,   "OFF"     },   /* filled in from the source dimensions */
    { 239, 100, "2.39:1"  },
    { 220, 100, "2.20:1"  },
    { 200, 100, "2.00:1"  },
    { 185, 100, "1.85:1"  },
    { 166, 100, "1.66:1"  },
};

int se_aspect_valid(int ratio_id)
{
    return ratio_id >= 0 && ratio_id < SE_ASPECT_COUNT;
}

const char *se_aspect_name(int ratio_id)
{
    return se_aspect_valid(ratio_id) ? RATIOS[ratio_id].name : "OFF";
}

int se_aspect_ratio(int ratio_id, int *num, int *den)
{
    if (!se_aspect_valid(ratio_id) || ratio_id == SE_ASPECT_OFF) return 0;
    if (num) *num = RATIOS[ratio_id].num;
    if (den) *den = RATIOS[ratio_id].den;
    return 1;
}

int se_aspect_window_of(int source_w, int source_h, int ratio_id, int offset,
                        se_aspect_window *out)
{
    int h;

    if (!out || !se_aspect_valid(ratio_id) || source_w <= 0 || source_h <= 2)
        return -1;

    if (ratio_id == SE_ASPECT_OFF) {
        h = source_h & ~1;          /* native, still forced even */
    } else {
        const int num = RATIOS[ratio_id].num;
        const int den = RATIOS[ratio_id].den;

        /* round(source_w / ratio) in integers: (w*den + num/2) / num.
         * 5616 wide at 2.39 -> 2350 rows, at 2.20 -> 2552, at 2.00 -> 2808. */
        h = (int)(((long)source_w * den + num / 2) / num);
        h &= ~1;                    /* even: the demosaic walks rows in pairs */

        /* A ratio taller than the sensor (1.66 on a 3:2 frame is not, but a
         * future 1.00 would be) is not a crop: hand the frame back whole. */
        if (h >= source_h) h = source_h & ~1;
    }

    if (h < 2) h = 2;

    {
        int top = (source_h - h) / 2 + offset;

        /* Clamp the window inside the frame. Bias wins over centring when it
         * would push the window off the sensor. */
        if (top < 0) top = 0;
        if (top > source_h - h) top = source_h - h;
        if (top + h > source_h) h = source_h - top;

        out->top    = top;
        out->height = h;
    }
    return 0;
}