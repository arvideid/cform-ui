#ifndef CF_BACKEND_SOFT_INTERNAL_H
#define CF_BACKEND_SOFT_INTERNAL_H

#include <stdbool.h>
#include <stdint.h>

#include "cf/backend.h"

/*
 * The pixels one rect reaches, as a half-open range of column and row numbers: a pixel
 * stands in the box when `x0 <= x < x1` and `y0 <= y < y1`. Both bounds come from flooring
 * and ceiling the rect's own edges, so a span keeps every pixel the rect covers, and every
 * step after that is an integer comparison. That is the whole reason a byte comparison of
 * two runs of one stream can mean anything: no rounding mode, no accumulation, no clock.
 *
 * A box with no columns or no rows is a legitimate answer and costs nothing to walk, which
 * is how a rect off the frame, a clip of no extent of its own and a command whose edges are
 * not numbers all end up - as nothing drawn, counted as skipped.
 */
typedef struct soft_box {
    int32_t x0;
    int32_t y0;
    int32_t x1;
    int32_t y1;
} soft_box;

/* One upload's own bytes and the extent they came in at. The renderer copies what it is
 * handed, so the buffer the host uploaded from dies when the host says so and not one pixel
 * of the frame depends on it afterwards. */
typedef struct soft_texture {
    uint32_t width;
    uint32_t height;
    uint8_t *pixels;
} soft_texture;

static inline bool soft_box_empty(soft_box box) {
    return box.x1 <= box.x0 || box.y1 <= box.y0;
}

/*
 * The rect cut three ways: by the clip it names (a clip of no extent being the output
 * itself, which paint.h says the device bounds without being told), by the frame's own
 * pixels, and by nothing else. Everything the renderer draws goes through here, so no
 * command can write outside the buffer it was handed however far offscreen it stands.
 */
soft_box soft_box_of(const cf_software *frame, cf_rect rect, cf_rect clip);

/*
 * The corner a box will actually round by: floored, never negative, never past half the
 * shorter side. The same bound the SDL backend's perimeter takes, because a radius past
 * that would curl one corner's arc past the opposite corner's centre.
 */
uint32_t soft_radius(soft_box box, float radius);

/*
 * Whether a pixel stands inside the box, corner arcs included. A pixel outside the span is
 * out whatever the radius; one inside a corner's quarter is kept only when its centre lies
 * no further from that corner's centre than the radius, measured in half-pixels so the
 * distance test stays whole. A pixel in no corner's quarter is inside the box.
 */
bool soft_covers(soft_box box, uint32_t radius, int32_t x, int32_t y);

/* One pixel, source over what the frame already holds. The caller has it inside the frame. */
void soft_blend(cf_software *frame, int32_t x, int32_t y, cf_color color);

/* Every pixel of the box the rounded corners keep, blended with the color. */
void soft_fill(cf_software *frame, soft_box box, uint32_t radius, cf_color color);

#endif /* CF_BACKEND_SOFT_INTERNAL_H */
