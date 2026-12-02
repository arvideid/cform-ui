#include <stdio.h>

#include "cf/build.h"
#include "cf/widget.h"

/*
 * The room a spoken number is given. How many digits a page's measurement needs is not knowable at
 * the call, so the bar states a bound and says nothing when the number does not fit: half a figure
 * in a dump someone reads out is worse than no figure, and a value needing more bytes than this is
 * a page measuring something no bar can show the difference in.
 */
#define PROGRESS_SPOKEN_BYTES 32u

/*
 * How far along the number is, as the share of the bar the filled part asks for. The reading is of
 * the number the page wrote rather than of the clamped one, because a range with no distance in it
 * is one end written twice: the honest answer to that is whether the page has reached it, and a
 * value below such an end is work that has not started rather than work that is at the line.
 *
 * The bounds are stated because a share of a box means what is between none of it and all of it.
 * The two halves are laid as flexible boxes today, which is where a negative claim would be refused
 * and where width past the row's could not be found anyway - so no frame today can tell this
 * function from the layout's own guard, and the day the halves are laid some other way is the day
 * the guard here is the only thing keeping a bar inside itself.
 */
static float progress_share(cf_range measured, float value) {
    const float span = measured.high - measured.low;

    if (span <= 0.0f) {
        return value >= measured.high ? 1.0f : 0.0f;
    }

    const float part = (value - measured.low) / span;

    return part < 0.0f ? 0.0f : (part > 1.0f ? 1.0f : part);
}

/* The number as the bar draws it, which is the number a bridge hears: a page whose value sits past
 * the end it stated is announced at that end rather than at the arithmetic it wrote. */
static float progress_clamp(cf_range measured, float value) {
    if (value < measured.low) {
        return measured.low;
    }

    return value > measured.high ? measured.high : value;
}

cf_node cf_progress(cf_ctx *ctx, const char *name, cf_range measured) {
    cf_node node = {.style = cf_style_default()};

    if (ctx == NULL || name == NULL || measured.value == NULL || measured.high < measured.low) {
        return node;
    }

    cf_node *parts = cf_frame_alloc(ctx, 2u * sizeof *parts);
    char *spoken = cf_frame_alloc(ctx, PROGRESS_SPOKEN_BYTES);

    /* Both boxes and the words come from the same frame, so a run of out either declares the whole
     * bar or declares no bar: a line that stopped short of its number would be read as the work
     * stopping short of its end. */
    if (parts == NULL || spoken == NULL) {
        return node;
    }

    const float part = progress_share(measured, *measured.value);
    const float bounded = progress_clamp(measured, *measured.value);
    const cf_theme *theme = cf_theme_of(ctx);
    const int room = snprintf(spoken, PROGRESS_SPOKEN_BYTES, "%g", (double)bounded);

    node.value =
        (cf_string){spoken, room > 0 && room < (int)PROGRESS_SPOKEN_BYTES ? (uint32_t)room : 0u};

    if (theme != NULL) {
        node.style = theme->variants[CF_ROLE_PROGRESS].base;
    }

    /* Two boxes in a row answer one number, and the row and how its boxes stand in it are the
     * control's shape rather than a look: the filled part and the room ahead of it take the width
     * in the ratio of the number, stretched to the bar's depth rather than centred on its line,
     * because a filled part with no height is a measurement nobody can see and a bar is read as one
     * line rather than as a mark riding on a track. A design system that resized the bar moves both
     * halves with it, and no percentage of the bar is stated anywhere, so nothing here depends on a
     * length the layout would have had to know already. */
    node.style.direction = CF_DIRECTION_ROW;
    node.style.align_items = CF_ALIGN_STRETCH;
    node.key = cf_ctx_key(ctx, name);
    node.role = CF_ROLE_PROGRESS;
    node.access = CF_ACCESS_PROGRESS;

    const cf_style bare = cf_style_default();

    parts[0] = (cf_node){.style = bare};
    parts[0].style.flex_grow = part;
    parts[1] = (cf_node){.style = bare};
    parts[1].style.flex_grow = 1.0f - part;

    /* The one tone a design system reserves for what a person decided is also the tone of the work
     * they asked for, so the fill needs no second accent: it is the ink the page is read in, which
     * is what a range's mark and a ring's dot wear as well. */
    if (theme != NULL) {
        parts[0].style.background = (cf_opt_color){.present = true, .value = theme->ink};
    }

    node.children = parts;
    node.child_count = 2u;

    return node;
}
