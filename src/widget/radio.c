#include <stdio.h>

#include "cf/build.h"
#include "cf/widget.h"

/*
 * The shape an option keeps to itself.
 *
 * The ring's size is the family's - a denser design system states its own box - but the mark inside
 * it is the control's arithmetic: the same dot has to be what the layout centres and what a person
 * reads as "this one", and a theme that resized the box would otherwise leave a mark that filled it
 * whole. The tone is the page's ink, which is the tone the family's keyboard edge wears as well:
 * two marks in two places a ring cannot confuse.
 */
#define RADIO_DOT 10.0f

/* A group name and an option's number, joined: the key the keyboard ask and the arrow walk both
 * resolve. Long enough for a name a person could read out, and a group whose name does not fit
 * declares no option rather than two with the same key. */
#define RADIO_KEY_BYTES 96u

/* What the option keeps for the doors it drives: the context to read the press off, the group's
 * number and its bounds, this option's own number and key, and the caller's word that it moved. The
 * bytes live in the frame arena beside the frame that declared them. */
typedef struct radio_data {
    cf_ctx *ctx;
    cf_group group;
    int value;
    cf_name key;
    cf_on_press on_pick;
    void *user_data;
} radio_data;

/* The key of one option of one group. Interned rather than kept as bytes, because the ask outlives
 * the buffer it was spelled in: the diff that honours it looks the box up by this number. */
static cf_name radio_option_key(cf_ctx *ctx, const char *group, int value) {
    char name[RADIO_KEY_BYTES];
    const int room = snprintf(name, sizeof name, "%s/%d", group, value);

    if (room <= 0 || (size_t)room >= sizeof name) {
        return CF_NO_NAME;
    }

    return cf_ctx_key(ctx, name);
}

/*
 * One move of the group's answer. The keyboard is asked for whatever the hand took, so an arrow
 * that landed on the option already chosen still brings the ring there - the ask is what a box that
 * is not focusable this frame cannot do, which is why it is an ask and not a call. A number that
 * was already the answer writes the same int and rings no door: a choice that did not change is not
 * a thing to be told about, and a page that saves on the door would save the same bytes twice.
 */
static void radio_pick(cf_event *event, radio_data *box, int asked, cf_name asked_key) {
    cf_focus_key(box->ctx, asked_key);

    if (*box->group.chosen == asked) {
        return;
    }

    *box->group.chosen = asked;

    if (box->on_pick != NULL) {
        box->on_pick(box->ctx, cf_node_id(box->ctx, event->target), box->user_data);
    }

    cf_report_change(box->ctx, event);
}

/*
 * Where an arrow lands: one along the group's numbers from the answer the group holds, wrapping at
 * either end. The base is the page's number rather than this option's, for two reasons that are the
 * same reason: a page that moved its own answer between frames is the answer a person is walking
 * on, and two repeats that arrive inside one frame's batch take two steps rather than being
 * swallowed by the box that has not been rebuilt yet. A group of one is walked onto itself, which
 * is the honest answer for a group with nowhere to go rather than a key that does nothing at all.
 */
static int radio_step(const radio_data *box, int delta) {
    const int count = (int)box->group.count;
    int asked = *box->group.chosen + delta;

    if (asked < 0) {
        asked = count - 1;
    } else if (asked >= count) {
        asked = 0;
    }

    return asked;
}

/*
 * The doors a press comes through, in the shape a switch keeps: the down books the pointer so the
 * hold keeps its paint, and the up counts only while the book is still open and the pointer came
 * back inside the box. A drag that leaves is nobody's answer, and so is a release the frame laid no
 * box for.
 */
static void radio_pointer(cf_event *event, void *user_data) {
    radio_data *box = user_data;

    if (event->type == CF_EVENT_POINTER_DOWN) {
        cf_capture(event);
        return;
    }

    if (event->type != CF_EVENT_POINTER_UP) {
        return;
    }

    const cf_rect *rect = cf_frame_rect(box->ctx, event->target);

    if (rect == NULL || !cf_pressed(box->ctx, cf_node_id(box->ctx, event->target))) {
        return;
    }

    if (event->position.x < rect->x || event->position.x >= rect->x + rect->width ||
        event->position.y < rect->y || event->position.y >= rect->y + rect->height) {
        return;
    }

    radio_pick(event, box, box->value, box->key);
}

/* Enter and the space bar pick the option the keyboard stands on, with no rect read: a box laid out
 * of sight is still the box a person is standing on. */
static void radio_activate(cf_event *event, void *user_data) {
    radio_data *box = user_data;

    radio_pick(event, box, box->value, box->key);
}

/*
 * The keys a group answers, in the shape the platform's own radios take: the axis the options run
 * along and its opposite both walk the group, wrapping, and Home and End go to the ends. A chord
 * with a shell key in it is the host's to keep, and every key the option served stops there - an
 * arrow that also scrolled the pane would move the page out from under the hand setting it.
 */
static void radio_key(cf_event *event, void *user_data) {
    radio_data *box = user_data;
    const bool shell =
        (event->mods & ((uint32_t)CF_MOD_CONTROL | (uint32_t)CF_MOD_ALT | (uint32_t)CF_MOD_META)) !=
        0u;
    int asked = box->value;
    bool served = true;

    if (shell || event->type != CF_EVENT_KEY_DOWN) {
        return;
    }

    switch (event->key) {
    case CF_KEY_UP:
    case CF_KEY_LEFT:
        asked = radio_step(box, -1);
        break;

    case CF_KEY_DOWN:
    case CF_KEY_RIGHT:
        asked = radio_step(box, 1);
        break;

    case CF_KEY_HOME:
        asked = 0;
        break;

    case CF_KEY_END:
        asked = (int)box->group.count - 1;
        break;

    default:
        served = false;
        break;
    }

    if (!served) {
        return;
    }

    /* The neighbour is only worth moving onto if it can be named: an option whose key does not fit
     * declares no box, so landing the choice on it would leave the page holding an answer nothing
     * on the page states or shows. */
    const cf_name neighbour = radio_option_key(box->ctx, box->group.name, asked);

    if (neighbour == CF_NO_NAME) {
        return;
    }

    cf_stop(event);
    radio_pick(event, box, asked, neighbour);
}

cf_node cf_radio(cf_ctx *ctx, cf_group group, int value, cf_on_press on_pick, void *user_data) {
    cf_node node = {.style = cf_style_default()};

    if (ctx == NULL || group.name == NULL || group.chosen == NULL || group.count == 0u ||
        value < 0 || (uint32_t)value >= group.count) {
        return node;
    }

    const cf_name key = radio_option_key(ctx, group.name, value);
    /* The doors' bytes and the chosen option's mark are cut together, so a frame that ran out
     * either holds the whole control or declares none: a chosen box painted as though it were
     * nobody's answer is a lie about the page, and a lie is worse than an empty slot. */
    void *bytes = cf_frame_alloc(ctx, sizeof(radio_data) + sizeof(cf_node));

    if (key == CF_NO_NAME || bytes == NULL) {
        return node;
    }

    radio_data *data = bytes;
    cf_node *dot = (cf_node *)((char *)bytes + sizeof(radio_data));

    *data = (radio_data){.ctx = ctx,
                         .group = group,
                         .value = value,
                         .key = key,
                         .on_pick = on_pick,
                         .user_data = user_data};

    const bool chosen = *group.chosen == value;
    const cf_theme *theme = cf_theme_of(ctx);

    if (theme != NULL) {
        node.style = theme->variants[CF_ROLE_RADIO].base;
    }

    /* How the mark sits inside the ring is the control's shape and not a look: the dot is centred
     * on both axes whatever the design system states the box as, so a family that moved to 24pt
     * moves the mark with it instead of leaving it in the corner. */
    node.style.direction = CF_DIRECTION_ROW;
    node.style.justify_content = CF_JUSTIFY_CENTER;
    node.style.align_items = CF_ALIGN_CENTER;

    node.key = key;
    node.role = CF_ROLE_RADIO;
    node.access = CF_ACCESS_RADIO;
    node.checked = chosen;
    /* One stop for the group: the answer is the box the keyboard reaches, and Tab walks in and out
     * of the group at it. A group whose number sits outside its options therefore has no stop at
     * all, which is the page seeing that it lost its answer. */
    node.focusable = chosen;
    node.handlers.pointer = radio_pointer;
    node.handlers.pointer_data = data;
    node.handlers.key = radio_key;
    node.handlers.key_data = data;
    node.handlers.activate = radio_activate;
    node.handlers.activate_data = data;

    if (chosen) {
        const cf_style bare = cf_style_default();

        *dot = (cf_node){.style = bare};
        dot->style.width = CF_PT(RADIO_DOT);
        dot->style.height = CF_PT(RADIO_DOT);
        dot->style.radius = RADIO_DOT / 2.0f;
        dot->style.flex_shrink = 0.0f;

        /* The mark takes the ink the page is read in, as the range's filled part does: the family
         * states the ring, and the one tone a design system reserves for what a person has decided
         * is already the tone its text carries. A page with no design system draws its own dot. */
        if (theme != NULL) {
            dot->style.background = (cf_opt_color){.present = true, .value = theme->ink};
        }

        node.children = dot;
        node.child_count = 1u;
    }

    return node;
}
