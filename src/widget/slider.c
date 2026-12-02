#include <stdio.h>

#include "cf/build.h"
#include "cf/widget.h"

/*
 * The shape a range keeps to itself.
 *
 * Where the mark sits along the bar is the control's own arithmetic rather than a design
 * decision: the same number has to be what a drag reads off the pointer and what the layout
 * writes back, and a theme that resized the mark would move one without the other. The bar's
 * tone, its height and the focused ring come from the design system instead.
 */
#define SLIDER_MARK 18.0f

/* What the control keeps for the doors it drives: the context to read the bar's rect off, the
 * number and its bounds by value, and the caller's word that it moved. */
typedef struct slider_data {
    cf_ctx *ctx;
    cf_range range;
    cf_on_press on_change;
    void *user_data;
} slider_data;

static float slider_clamp(const cf_range *range, float asked) {
    if (asked < range->low) {
        return range->low;
    }

    return asked > range->high ? range->high : asked;
}

/* A step is the difference between two answers a page is willing to give, so the number a
 * person lands on is the nearest one above the low end rather than the nearest to nothing:
 * a range from 2.5 in halves reads 2.5, 3, 3.5 and never 2.75. */
static float slider_snap(const cf_range *range, float asked) {
    const float bounded = slider_clamp(range, asked);

    if (range->step <= 0.0f) {
        return bounded;
    }

    const float counts = (bounded - range->low) / range->step;
    const float whole = counts < 0.0f ? 0.0f : (float)(int)(counts + 0.5f);

    return slider_clamp(range, range->low + whole * range->step);
}

/* One move of the number: the caller's holds it, whoever asked to be told is told, and the
 * change door the field uses reports it so a live region can say the new words out. A number
 * that did not move is not a change, and a page whose range has no room in it never hears the
 * difference between the two. */
static void slider_write(slider_data *box, cf_event *event, float asked) {
    const float moved = slider_snap(&box->range, asked);

    if (moved == *box->range.value) {
        return;
    }

    *box->range.value = moved;

    if (box->on_change != NULL) {
        box->on_change(box->ctx, cf_node_id(box->ctx, event->target), box->user_data);
    }

    cf_report_change(box->ctx, event);
}

/* How far along the bar a number stands, in the same units the layout grows the filled part
 * by: the mark's centre travels from half its own width to the bar's width less that, so the
 * whole mark stays on the bar at both ends and no page has to reserve room for a knob that
 * hangs off them. */
static float slider_fraction(const cf_range *range, float value) {
    if (range->high <= range->low) {
        return 0.0f;
    }

    const float part = (slider_clamp(range, value) - range->low) / (range->high - range->low);

    return part < 0.0f ? 0.0f : (part > 1.0f ? 1.0f : part);
}

/* The number a hand asked for, read off where the pointer landed. The bar's rect is the ruler
 * and the mark's half-width is the inset, which is the inverse of what the layout was told to
 * grow by - so a grab in the middle of the mark keeps it there rather than jumping the value. */
static float slider_position(const slider_data *box, const cf_event *event) {
    const cf_rect *bar = cf_frame_rect(box->ctx, event->target);

    if (bar == NULL || bar->width <= SLIDER_MARK) {
        return *box->range.value;
    }

    const float travel = bar->width - SLIDER_MARK;
    const float part = (event->position.x - bar->x - SLIDER_MARK / 2.0f) / travel;

    return box->range.low + part * (box->range.high - box->range.low);
}

/*
 * A press moves the number to the pointer and holds the hand until it lets go. The hold is
 * the capture rather than a bit of the box's own: a drag that runs off the end of a short bar
 * keeps the value against the end it left, which is what a hand expects of a control it is
 * still holding, and a release outside the box changes nothing further.
 */
static void slider_pointer(cf_event *event, void *user_data) {
    slider_data *box = user_data;

    switch (event->type) {
    case CF_EVENT_POINTER_DOWN:
        if (event->button != (uint32_t)CF_POINTER_BUTTON_LEFT) {
            return;
        }

        cf_capture(event);
        slider_write(box, event, slider_position(box, event));
        return;

    case CF_EVENT_POINTER_MOVE:
        if (!cf_pressed(box->ctx, cf_node_id(box->ctx, event->target))) {
            return;
        }

        slider_write(box, event, slider_position(box, event));
        return;

    default:
        return;
    }
}

/*
 * The keys a range answers, in the shape the platform's own controls take: the axis the bar
 * runs along and its opposite both move the number, Page keys take a fifth of the range, and
 * the ends take the ends. A chord with a shell key in it is the host's to keep - the same rule
 * the page's own arrow walking keeps - and a key that moved something stops there, so the
 * focused bar never slides the page out from under the hand that is setting it.
 */
static void slider_key(cf_event *event, void *user_data) {
    slider_data *box = user_data;
    const float span = box->range.high - box->range.low;
    const float one = box->range.step > 0.0f ? box->range.step : span / 20.0f;
    const float page = box->range.step > 0.0f ? box->range.step * 10.0f : span / 5.0f;
    const bool shell =
        (event->mods & ((uint32_t)CF_MOD_CONTROL | (uint32_t)CF_MOD_ALT | (uint32_t)CF_MOD_META)) !=
        0u;
    float asked = *box->range.value;
    bool moved = true;

    if (shell || event->type != CF_EVENT_KEY_DOWN) {
        return;
    }

    switch (event->key) {
    case CF_KEY_UP:
    case CF_KEY_RIGHT:
        asked += one;
        break;

    case CF_KEY_DOWN:
    case CF_KEY_LEFT:
        asked -= one;
        break;

    case CF_KEY_PAGE_UP:
        asked += page;
        break;

    case CF_KEY_PAGE_DOWN:
        asked -= page;
        break;

    case CF_KEY_HOME:
        asked = box->range.low;
        break;

    case CF_KEY_END:
        asked = box->range.high;
        break;

    default:
        moved = false;
        break;
    }

    if (!moved) {
        return;
    }

    cf_stop(event);
    slider_write(box, event, asked);
}

cf_node cf_slider(cf_ctx *ctx, const char *name, cf_range range, cf_on_press on_change,
                  void *user_data) {
    cf_node node = {.style = cf_style_default()};

    if (ctx == NULL || name == NULL || range.value == NULL || range.high < range.low) {
        return node;
    }

    slider_data *data = cf_frame_alloc(ctx, sizeof *data);
    cf_node *parts = cf_frame_alloc(ctx, 3u * sizeof *parts);

    if (data == NULL || parts == NULL) {
        return node;
    }

    *data =
        (slider_data){.ctx = ctx, .range = range, .on_change = on_change, .user_data = user_data};

    const cf_theme *theme = cf_theme_of(ctx);
    const float part = slider_fraction(&range, *range.value);
    char *spoken = cf_frame_alloc(ctx, 32u);

    /* The number a bridge hears is the clamped one, so a caller whose value sits outside the
     * bounds it stated is announced at the end it is drawn at rather than at the number it
     * wrote. A frame that could not cut the bytes, or had no room for the whole number, says
     * nothing rather than half a sentence. */
    if (spoken != NULL) {
        const int room = snprintf(spoken, 32u, "%g", (double)slider_clamp(&range, *range.value));

        node.value = (cf_string){spoken, room > 0 && room < 32 ? (uint32_t)room : 0u};
    }

    if (theme != NULL) {
        node.style = theme->variants[CF_ROLE_SLIDER].base;
    }

    /* The row and how its boxes stand in it are the control's shape rather than a look: the
     * mark has to sit between the two boxes that share the width out, whatever the design
     * system says the bar is drawn as. */
    node.style.direction = CF_DIRECTION_ROW;
    node.style.align_items = CF_ALIGN_CENTER;
    node.key = cf_ctx_key(ctx, name);
    node.role = CF_ROLE_SLIDER;
    node.access = CF_ACCESS_SLIDER;
    node.focusable = true;
    node.handlers.pointer = slider_pointer;
    node.handlers.pointer_data = data;
    node.handlers.key = slider_key;
    node.handlers.key_data = data;

    /* Three boxes in a row answer one number: the filled part and the space ahead of the mark
     * take the free width in the ratio of the value, and the mark between them is the width
     * nobody is allowed to shrink. No percentage of the bar is stated anywhere, which is why
     * the mark sits inside the bar at both ends with nothing subtracted from a length the
     * layout would have had to know already. */
    const cf_style bare = cf_style_default();

    parts[0] = (cf_node){.style = bare};
    parts[0].style.flex_grow = part;
    parts[1] = (cf_node){.style = bare};
    parts[1].style.width = CF_PT(SLIDER_MARK);
    parts[1].style.height = CF_PT(SLIDER_MARK);
    parts[1].style.radius = SLIDER_MARK / 2.0f;
    parts[1].style.flex_shrink = 0.0f;
    parts[2] = (cf_node){.style = bare};
    parts[2].style.flex_grow = 1.0f - part;

    /* The two boxes that divide the free width take the bar's own depth rather than the nothing
     * their content asks for: a filled part with no height is a number nobody can see. The mark
     * keeps the size stated above and rides centred on the line, which is why the row is aligned to
     * the centre instead of stretched - a thumb proud of its track is what a hand aims at. */
    parts[0].style.align_self = CF_ALIGN_STRETCH;
    parts[2].style.align_self = CF_ALIGN_STRETCH;

    if (theme != NULL) {
        parts[0].style.background = (cf_opt_color){.present = true, .value = theme->ink};
        parts[1].style.background =
            (cf_opt_color){.present = true, .value = theme->page.background.value};
        parts[1].style.border = (cf_box){CF_PT(2.0f), CF_PT(2.0f), CF_PT(2.0f), CF_PT(2.0f)};
        parts[1].style.border_color = (cf_opt_color){.present = true, .value = theme->ink};
    }

    node.children = parts;
    node.child_count = 3u;

    return node;
}
