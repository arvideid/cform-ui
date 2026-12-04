/*
 * The geometry of the reference renderer: which pixels a rect reaches, which of them a
 * rounded corner keeps, and how one color lands on top of another. Everything here is
 * whole-number arithmetic on purpose - the frame has to come out the same byte on the
 * machine that wrote it and on the one that compares it years later, and a float that
 * rounds the other way at another optimization level would make a byte comparison mean
 * nothing. The two places a float is read at all are the edges of a rect and the radius of
 * a corner, and both are floored or ceiled to a pixel boundary before any test runs.
 */
#include "internal.h"

#include <stddef.h>

#include "cf/base.h"

/*
 * Truncation goes toward zero, so a negative edge needs the whole below it rather than the
 * one it lands on. The range is checked first: an edge no int32 can hold is not a place
 * anybody draws, and a value that is not a number fails every comparison here and so
 * arrives at zero on both of its edges - an empty span, which is what a rect nobody can
 * locate should cost.
 */
static int32_t soft_floor(float value) {
    if (!(value > -2147483000.0f && value < 2147483000.0f)) {
        return 0;
    }

    const int32_t whole = (int32_t)value;

    return value < (float)whole ? whole - 1 : whole;
}

static int32_t soft_ceil(float value) {
    if (!(value > -2147483000.0f && value < 2147483000.0f)) {
        return 0;
    }

    const int32_t whole = (int32_t)value;

    return value > (float)whole ? whole + 1 : whole;
}

/* Keeps the pixels both ranges reach. An empty answer stays empty either way round. */
static soft_box soft_clip_to(soft_box box, soft_box keep) {
    if (keep.x0 > box.x0) {
        box.x0 = keep.x0;
    }

    if (keep.y0 > box.y0) {
        box.y0 = keep.y0;
    }

    if (keep.x1 < box.x1) {
        box.x1 = keep.x1;
    }

    if (keep.y1 < box.y1) {
        box.y1 = keep.y1;
    }

    return box;
}

soft_box soft_box_of(const cf_software *frame, cf_rect rect, cf_rect clip) {
    soft_box box = {soft_floor(rect.x), soft_floor(rect.y), soft_ceil(rect.x + rect.width),
                    soft_ceil(rect.y + rect.height)};

    /* A clip of no extent names the output rather than a box inside it, which is the one
     * reading paint.h gives it; a stated clip is cut into the rect the same way. */
    if (clip.width > 0.0f && clip.height > 0.0f) {
        const soft_box cut = {soft_floor(clip.x), soft_floor(clip.y),
                              soft_ceil(clip.x + clip.width), soft_ceil(clip.y + clip.height)};
        box = soft_clip_to(box, cut);
    }

    if (frame != NULL) {
        const soft_box output = {0, 0, (int32_t)frame->width, (int32_t)frame->height};
        box = soft_clip_to(box, output);
    }

    return box;
}

uint32_t soft_radius(soft_box box, float radius) {
    if (!(radius > 0.0f) || soft_box_empty(box)) {
        return 0u;
    }

    const uint32_t columns = (uint32_t)(box.x1 - box.x0);
    const uint32_t rows = (uint32_t)(box.y1 - box.y0);
    const uint32_t half = (columns < rows ? columns : rows) / 2u;

    if (radius >= (float)half) {
        return half;
    }

    return (uint32_t)soft_floor(radius);
}

bool soft_covers(soft_box box, uint32_t radius, int32_t x, int32_t y) {
    if (x < box.x0 || x >= box.x1 || y < box.y0 || y >= box.y1) {
        return false;
    }

    if (radius == 0u) {
        return true;
    }

    /*
     * Distances doubled, so a pixel's centre (which sits at a half) and a corner's centre
     * (which sits on a whole) compare as whole numbers: the quarter circle then keeps a
     * pixel when the doubled offsets from its corner's centre still land inside the doubled
     * radius. Four corners, one test: a pixel past none of them is in the box's middle.
     */
    const int64_t r = (int64_t)radius;
    const int64_t left = 2 * ((int64_t)box.x0 + r);
    const int64_t right = 2 * ((int64_t)box.x1 - r);
    const int64_t top = 2 * ((int64_t)box.y0 + r);
    const int64_t bottom = 2 * ((int64_t)box.y1 - r);
    const int64_t px = 2 * (int64_t)x + 1;
    const int64_t py = 2 * (int64_t)y + 1;

    int64_t dx = 0;
    int64_t dy = 0;

    if (px < left) {
        dx = left - px;
    } else if (px >= right) {
        dx = px - right;
    }

    if (py < top) {
        dy = top - py;
    } else if (py >= bottom) {
        dy = py - bottom;
    }

    return dx * dx + dy * dy <= 4 * r * r;
}

/* One channel, source over destination, rounded by the half that a byte can hold. */
static uint8_t soft_over(uint8_t dst, uint8_t src, uint32_t alpha) {
    return (uint8_t)(((uint32_t)src * alpha + (uint32_t)dst * (255u - alpha) + 127u) / 255u);
}

/*
 * The pixel array going NULL is what a destroyed renderer reads, so the blend has to stop there.
 * The alpha test is not a rule but arithmetic: a color with nothing in it blends back to the byte
 * it landed on, so skipping it costs a frame nothing and saves the loop its four divisions.
 */
void soft_blend(cf_software *frame, int32_t x, int32_t y, cf_color color) {
    if (frame->pixels == NULL || color.alpha == 0u) {
        return;
    }

    uint8_t *pixel = frame->pixels + ((size_t)y * frame->width + (size_t)x) * 4u;

    pixel[0] = soft_over(pixel[0], color.red, color.alpha);
    pixel[1] = soft_over(pixel[1], color.green, color.alpha);
    pixel[2] = soft_over(pixel[2], color.blue, color.alpha);
    pixel[3] = (uint8_t)(color.alpha + (uint32_t)pixel[3] * (255u - color.alpha) / 255u);
}

void soft_fill(cf_software *frame, soft_box box, uint32_t radius, cf_color color) {
    for (int32_t y = box.y0; y < box.y1; ++y) {
        for (int32_t x = box.x0; x < box.x1; ++x) {
            if (soft_covers(box, radius, x, y)) {
                soft_blend(frame, x, y, color);
            }
        }
    }
}
