#include "cf/build.h"
#include <stdio.h>
#include <string.h>

#include "cf/widget.h"

/* The bytes one scroller keeps for the dispatch it drives: the context to
 * read the rects the wheel walks between, the name the offset block
 * lives under, and the name the hand's own block lives under. They live in the
 * frame arena beside the frame that declared them. */
typedef struct scroll_data {
    cf_ctx *ctx;
    cf_name key;
    cf_name gesture;
} scroll_data;

/*
 * One wheel notch walks ninety-six points. SDL reports a detent as one whole notch and
 * leaves the system's lines-per-wheel setting where it found it, so this number is the
 * whole distance a click moves the page rather than a per-line one. A browser walks about
 * a hundred points for the same click; a pane that moves half of it reads as a page that
 * trails the hand rather than one that answers it.
 */
#define WHEEL_NOTCH 96.0f

/* The points a held wheel ignores before the pane moves: the hand is still settling
 * on the button, and a page that glided off the first pixel of jitter would read as a
 * page that cannot hold still. */
#define AUTOSCROLL_DEAD 6.0f
/* How fast a pane glides for every point the pointer sits past that band, and the
 * speed it never passes. A browser gathers as the hand travels and stops short of a
 * wheel flick; these are that shape rather than its numbers. */
#define AUTOSCROLL_GAIN 12.0f
#define AUTOSCROLL_MAX 1600.0f

/*
 * What a hand on the pane leaves behind between frames.
 *
 * The anchor is where the wheel went down and the speed is what the distance from it
 * now asks for. The measured box rides along because a frame being declared has no
 * rects at all - the glide has to clamp against the last box that was laid out, and
 * the next wheel, press or reveal corrects it for the price of one event.
 */
typedef struct scroll_gesture {
    cf_point anchor;
    float velocity;
    float viewport;
    float content;
    bool held;
} scroll_gesture;

/*
 * The gesture block rides beside the offset under a name built from the pane's own:
 * two panes named differently cannot collide, and a page that renames a pane loses
 * the session with the offset, which is what a reader expects of what is to them a
 * different pane. The bytes are cut from the frame arena, which is where everything
 * else a declaration hands to the run lives.
 */
static cf_name gesture_key(cf_ctx *ctx, const char *name) {
    const size_t needed = strlen(name) + sizeof("#gesture");
    char *held = cf_frame_alloc(ctx, needed);

    if (held == NULL) {
        return CF_NO_NAME;
    }

    snprintf(held, needed, "%s#gesture", name);

    return cf_ctx_key(ctx, held);
}

/* The speed a hand sitting `travel` points from the anchor asks for: nothing inside
 * the dead band, then a proportion of the distance, then the cap - signed, so a
 * pointer above the anchor walks the page back up the way rolling up does. */
static float glide_speed(float travel) {
    const float away = travel < 0.0f ? -travel : travel;
    const float past = away - AUTOSCROLL_DEAD;

    if (past <= 0.0f) {
        return 0.0f;
    }

    float capped = past * AUTOSCROLL_GAIN;

    if (capped > AUTOSCROLL_MAX) {
        capped = AUTOSCROLL_MAX;
    }

    return travel < 0.0f ? -capped : capped;
}

static uint32_t content_of(const cf_ctx *ctx, uint32_t viewport_slot) {
    const cf_tree *tree = cf_frame_tree(ctx);

    if (tree == NULL || viewport_slot == CF_NO_LINK) {
        return CF_NO_LINK;
    }

    return tree->child_slots[tree->child_start[viewport_slot]];
}

static void scroll_pointer(cf_event *event, void *user_data) {
    scroll_data *scroll = user_data;
    scroll_gesture *gesture = cf_state(scroll->ctx, scroll->gesture, sizeof *gesture);

    if (gesture == NULL) {
        return;
    }

    /* A frame that laid nothing has no viewport to walk within, and the notch is measured
     * against that box rather than assumed from the declaration. Whoever is under the hand
     * leaves the box it measured in the gesture, so the glide clamps against what the reader
     * is looking at rather than against the frame that declared it. */
    const cf_rect *viewport = cf_frame_rect(scroll->ctx, event->target);
    const uint32_t content_slot = content_of(scroll->ctx, event->target);
    const cf_rect *content =
        content_slot != CF_NO_LINK ? cf_frame_rect(scroll->ctx, content_slot) : NULL;

    if (viewport == NULL || content == NULL) {
        return;
    }

    gesture->viewport = viewport->height;
    gesture->content = content->height;

    switch (event->type) {
    case CF_EVENT_SCROLL: {
        cf_scroll *held = cf_scroll_of(scroll->ctx, scroll->key);

        if (held == NULL) {
            return;
        }

        const float walked = cf_scroll_clamp(held->offset + event->wheel.y * WHEEL_NOTCH,
                                             gesture->viewport, gesture->content);

        /* A pane that moves takes the notch and the tree hears nothing more of it.
         * One already at its end lets the notch climb on, so a scroll inside a
         * scroll chains to the one outside the way a reader expects instead of
         * running out at the first column that happens to be under the pointer. */
        if (walked != held->offset) {
            held->offset = walked;
            cf_stop(event);
        }

        return;
    }

    case CF_EVENT_POINTER_DOWN:
        if (event->button != (uint32_t)CF_POINTER_BUTTON_MIDDLE) {
            return;
        }

        /* The wheel's press opens a session and holds the pointer, so the hand can
         * travel past the pane's edge and keep what it started. The pane that took it
         * stops the press: a scroll inside a scroll glides the one under the hand rather
         * than both at once, and the outer page hears nothing until the hand lets go. */
        gesture->anchor = event->position;
        gesture->velocity = 0.0f;
        gesture->held = true;
        cf_capture(event);
        cf_stop(event);
        return;

    case CF_EVENT_POINTER_MOVE:
        if (!gesture->held) {
            return;
        }

        gesture->velocity = glide_speed(event->position.y - gesture->anchor.y);

        /* The motion belongs to the frames ahead rather than to this event: a hand that
         * stops moving over a gliding page is a page that must keep going, and the only
         * way a frame is asked for twice is to ask for the next one. */
        if (gesture->velocity != 0.0f) {
            cf_request_frame(scroll->ctx);
        }

        return;

    case CF_EVENT_POINTER_UP:
    case CF_EVENT_POINTER_CANCEL:
        if (!gesture->held) {
            return;
        }

        /* Letting go ends the glide where it stands, and a hand the window lost ends it
         * the same way: the offset the session wrote is the reader's, the motion is not. */
        gesture->held = false;
        gesture->velocity = 0.0f;
        return;

    default:
        return;
    }
}

cf_node cf_scroller(cf_ctx *ctx, const char *name, const cf_node *children, uint32_t child_count) {
    cf_node node = {.style = cf_style_default()};

    if (ctx == NULL || name == NULL) {
        return node;
    }

    scroll_data *data = cf_frame_alloc(ctx, sizeof *data);
    cf_node *content = cf_frame_alloc(ctx, sizeof *content);
    cf_node *viewport_children = cf_frame_alloc(ctx, sizeof *viewport_children);

    if (data == NULL || content == NULL || viewport_children == NULL) {
        return node;
    }

    *data =
        (scroll_data){.ctx = ctx, .key = cf_ctx_key(ctx, name), .gesture = gesture_key(ctx, name)};

    const cf_node *carried = cf_children(ctx, children, child_count);
    cf_scroll *held = cf_scroll_of(ctx, data->key);
    scroll_gesture *gesture = cf_state(ctx, data->gesture, sizeof *gesture);

    /* A pane the hand put in motion keeps moving until the hand lets go. The interval
     * comes from the shell through cf_frame_seconds, which is the only door time has, and
     * the range is the box the last event measured - a declaration has no rects of its own
     * to look at.
     *
     * A glide that has walked all the range it had is over: the speed goes with it,
     * because an ask for a frame the pane cannot use would wake this page forever. */
    if (held != NULL && gesture != NULL && gesture->held && gesture->velocity != 0.0f) {
        const float walked =
            cf_scroll_clamp(held->offset + gesture->velocity * cf_frame_seconds(ctx),
                            gesture->viewport, gesture->content);

        if (walked == held->offset) {
            gesture->velocity = 0.0f;
        } else {
            held->offset = walked;
            cf_request_frame(ctx);
        }
    }

    /* The offset is read at declaration time, so this frame's layout moves
     * the content by it; the wheel handler writes it for the next one. */
    const float offset = held != NULL ? held->offset : 0.0f;

    *content = (cf_node){.style = cf_style_default(),
                         .children = carried,
                         .child_count = carried != NULL ? child_count : 0u};
    content->style.direction = CF_DIRECTION_COLUMN;
    content->style.position = CF_POSITION_RELATIVE;
    /* The wrapper keeps its whole height whatever the window shows of it:
     * the wheel's range is that height, and a shrunk wrapper walks nothing. */
    content->style.flex_shrink = 0.0f;
    content->style.inset.top = CF_PX(-offset);

    viewport_children[0] = *content;

    const cf_theme *theme = cf_theme_of(ctx);

    node.style = theme != NULL ? theme->variants[CF_ROLE_SCROLL].base : cf_style_default();
    node.role = CF_ROLE_SCROLL;
    /* A plain scroller announces as the region it is: what is worth saying about it is what it
     * holds, and a bridge that says "scroll area" at least tells a person where they are. */
    node.access = CF_ACCESS_SCROLL_AREA;
    /* The node carries the name its offset lives under, so the tree can read
     * this scroller's own block back from the record: a stable identity for the
     * diff, and the handle a keyboard reveal moves. */
    node.key = data->key;
    /* The scroll axis is the column's: the wrapper hugs what it carries
     * instead of stretching to the window and shrinking it to fit. */
    node.style.direction = CF_DIRECTION_COLUMN;
    node.style.clips_content = true;
    node.handlers.pointer = scroll_pointer;
    node.handlers.pointer_data = data;
    node.children = viewport_children;
    node.child_count = 1u;
    return node;
}
