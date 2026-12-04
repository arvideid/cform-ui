#include <math.h>
#include <string.h>

#include "cf/build.h"
#include "cf/node.h"
#include "cf/paint.h"
#include "cf/widget.h"

#include "cform_test.h"

/*
 * A range is a number the page keeps, drawn as a bar and moved by either hand. Every case runs real
 * frames through cf_frame_run, so the widths the layout gives the three boxes, the number a bridge
 * is handed and the float the build holds are all read the way a page reads them - including the
 * round trip from a mark's drawn centre back to the number that put it there.
 */
typedef struct page {
    float level;
    float low;
    float high;
    float step;
    bool disabled;
    int moves;
    int edits;
    cf_id last;
} page;

static void told(cf_ctx *ctx, cf_id node, void *user_data) {
    page *seen = user_data;

    seen->moves++;
    seen->last = node;
    (void)ctx;
}

/* The door a field's typing reports through, hung on the bar by the build rather than by the
 * widget: a page that validates on every move hangs it, and a page that reads its own float does
 * not. */
static void edited(cf_event *event, void *user_data) {
    page *seen = user_data;

    (void)event;
    seen->edits++;
}

static cf_node build_bar(cf_ctx *ctx, void *user_data) {
    page *seen = user_data;
    cf_style full = cf_style_default();
    cf_node bar = cf_slider(
        ctx, "level", (cf_range){&seen->level, seen->low, seen->high, seen->step}, told, seen);

    bar.name = cf_string_of("Volume");
    bar.disabled = seen->disabled;
    bar.handlers.change = edited;
    bar.handlers.change_data = seen;
    full.width = CF_PX(200.0f);
    full.height = CF_PX(200.0f);

    /* The child is handed through cf_col because the diff reads the tree after this function
     * returned, and an array on a build's stack is gone by then. */
    return cf_col(ctx, full, &bar, 1u);
}

static cf_ctx *context_of(bool themed) {
    cf_ctx *ctx = cf_ctx_new(
        (cf_ctx_config){.frame_bytes = 64u * 1024u, .theme = themed ? cf_theme_default() : NULL});

    if (ctx == NULL) {
        CF_CHECK(false, "the context starts");
    }

    return ctx;
}

/* A page whose range runs from 0 to 100 in fives and stands at forty to begin with. */
static void open_stepping(page *seen) {
    seen->level = 40.0f;
    seen->low = 0.0f;
    seen->high = 100.0f;
    seen->step = 5.0f;
}

static cf_command_list step(cf_ctx *ctx, page *seen) {
    cf_command_list stream = {0};
    cf_frame_run(ctx, build_bar, seen, (cf_size){.width = 200.0f, .height = 200.0f}, 1.0f / 60.0f,
                 &stream);

    return stream;
}

static const cf_tree *laid(cf_ctx *ctx) {
    return cf_frame_tree(ctx);
}

static uint32_t bar_slot(cf_ctx *ctx) {
    const cf_tree *tree = laid(ctx);
    const uint32_t root = cf_frame_root(ctx);

    if (tree == NULL || root == CF_NO_LINK) {
        return CF_NO_LINK;
    }

    return tree->child_slots[tree->child_start[root]];
}

/* One of the three boxes the bar is drawn from, by the order the widget declares them: the filled
 * part, the mark, the space ahead. */
static cf_rect part_rect(cf_ctx *ctx, uint32_t which) {
    const cf_tree *tree = laid(ctx);
    const uint32_t bar = bar_slot(ctx);
    cf_rect none = {0.0f, 0.0f, 0.0f, 0.0f};

    if (tree == NULL || bar == CF_NO_LINK) {
        return none;
    }

    const uint32_t slot = tree->child_slots[tree->child_start[bar] + which];
    const cf_rect *rect = cf_frame_rect(ctx, slot);

    return rect != NULL ? *rect : none;
}

static bool about(float actual, float wanted) {
    return fabsf(actual - wanted) < 0.5f;
}

/* The bar's own rect, which is the ruler a press is measured against. */
static cf_rect bar_rect(cf_ctx *ctx) {
    const cf_rect *rect = cf_frame_rect(ctx, bar_slot(ctx));

    return rect != NULL ? *rect : (cf_rect){0.0f, 0.0f, 0.0f, 0.0f};
}

/* A point so many across the bar, at its own middle height. */
static cf_point bar_point(const cf_rect *bar, float across) {
    return (cf_point){bar->x + across, bar->y + bar->height / 2.0f};
}

/* The bar as far as a bridge reads it, kept out of the case because a visit is a callback and C17
 * has no nested functions to hide one in. */
typedef struct heard {
    bool found;
    cf_access access;
    cf_string value;
    uint32_t states;
    uint32_t actions;
} heard;

static void hear_the_bar(const cf_semantic *node, void *user_data) {
    heard *kept = user_data;

    if (kept->found || node->access != CF_ACCESS_SLIDER) {
        return;
    }

    kept->found = true;
    kept->access = node->access;
    kept->value = node->value;
    kept->states = node->states;
    kept->actions = node->actions;
}

/*
 * The claim the whole widget rests on: the three widths are the number. A bar 200 across with an
 * 18-point mark has 180 to divide, so forty percent fills 72 and leaves 108 ahead of the mark - and
 * the frame after the page moved its own float says so without a message having been sent.
 */
static void the_bar_is_wide_as_the_number_says(void) {
    cf_ctx *ctx = context_of(true);
    page seen = {0};

    open_stepping(&seen);

    if (ctx == NULL) {
        return;
    }

    step(ctx, &seen);

    CF_CHECK(about(part_rect(ctx, 0u).width, 72.0f), "forty percent of the room is filled");
    CF_CHECK(about(part_rect(ctx, 1u).width, 18.0f), "the mark is the width nobody shrinks");
    CF_CHECK(about(part_rect(ctx, 2u).width, 108.0f), "and the rest waits ahead of it");

    /* The other axis is where a width-only check goes blind. The row lines its boxes up on the
     * mark's centre, so a box with nothing in it is asked for nothing in height, and a filled part
     * with no depth is a number the page holds but nobody sees - which is why the widget stretches
     * the two parts that divide the width and lets the mark keep the size it states. */
    CF_CHECK(about(part_rect(ctx, 0u).height, part_rect(ctx, 2u).height),
             "both parts that divide the width are as deep as each other");
    CF_CHECK(part_rect(ctx, 0u).height > 0.0f, "and deep enough to be painted at all");
    CF_CHECK(part_rect(ctx, 1u).height > part_rect(ctx, 0u).height,
             "while the mark stands proud of the track it rides");

    seen.level = 90.0f;
    seen.moves = 0;
    step(ctx, &seen);

    CF_CHECK(about(part_rect(ctx, 0u).width, 162.0f), "a float the page moved itself is drawn");
    CF_CHECK(about(part_rect(ctx, 2u).width, 18.0f),
             "and the space ahead keeps the mark on the bar");
    CF_CHECK(seen.moves == 0, "with nobody told, because nobody was asked");

    cf_ctx_free(ctx);
}

/* A bar a page lines up beside its own blocks is handed nothing to stretch against, and two of the
 * three boxes the widget builds state no length of their own: left to its content the bar is as
 * wide as its mark, which is a ring with no track under it and a number with no room to be drawn
 * in. The design system states a floor for exactly that page, and this is the frame that asks for
 * it. */
static cf_node build_beside(cf_ctx *ctx, void *user_data) {
    page *seen = user_data;
    cf_node bar = cf_slider(
        ctx, "level", (cf_range){&seen->level, seen->low, seen->high, seen->step}, NULL, NULL);
    cf_style line = cf_style_default();

    line.direction = CF_DIRECTION_ROW;
    line.align_items = CF_ALIGN_START;

    return cf_row(ctx, line, &bar, 1u);
}

static void a_bar_nobody_sized_is_still_long_enough_to_aim_at(void) {
    page seen = {0};
    cf_command_list stream = {0};

    open_stepping(&seen);

    cf_ctx *ctx = context_of(true);

    if (ctx == NULL) {
        return;
    }

    cf_frame_run(ctx, build_beside, &seen, (cf_size){.width = 240.0f, .height = 40.0f},
                 1.0f / 60.0f, &stream);

    CF_CHECK(about(bar_rect(ctx).width, 160.0f), "the bar is drawn at the floor, not at its mark");
    CF_CHECK(about(part_rect(ctx, 1u).width, 18.0f), "while the mark keeps the width it states");
    /* What is left of the bar once its edges and its mark are counted out is the whole room the
     * number has to be spent in - the same arithmetic the 200-point frame above divides. */
    CF_CHECK(about(part_rect(ctx, 0u).width, (160.0f - 2.0f - 18.0f) * 0.4f),
             "and the number still has a length to be spent along");
    CF_CHECK(about(part_rect(ctx, 2u).width, (160.0f - 2.0f - 18.0f) * 0.6f),
             "with the rest of it waiting ahead of the mark");

    cf_ctx_free(ctx);
}

/* The mark's drawn centre is where the number says it is, and grabbing it there moves nothing: the
 * layout's ratio and the inverse a press reads off the pointer are the same arithmetic. A control
 * that jumped on a grab would be the complaint every real slider is made of. */
static void grabbing_the_mark_leaves_the_number_where_it_was_grabbed(void) {
    cf_ctx *ctx = context_of(true);
    page seen = {0};

    open_stepping(&seen);

    if (ctx == NULL) {
        return;
    }

    step(ctx, &seen);

    const cf_rect mark = part_rect(ctx, 1u);
    const cf_point at = {mark.x + mark.width / 2.0f, mark.y + mark.height / 2.0f};

    cf_input(ctx, (cf_event){.type = CF_EVENT_POINTER_DOWN,
                             .position = at,
                             .button = (uint32_t)CF_POINTER_BUTTON_LEFT});
    cf_input(ctx, (cf_event){.type = CF_EVENT_POINTER_UP,
                             .position = at,
                             .button = (uint32_t)CF_POINTER_BUTTON_LEFT});

    CF_CHECK(about(seen.level, 40.0f), "the hand lands on the mark and the number stays");
    CF_CHECK(seen.moves == 0, "and a number that did not move tells nobody");
    CF_CHECK(seen.edits == 0, "and rings the change door no times either");

    cf_ctx_free(ctx);
}

/* A press somewhere else jumps the number, and the hand is held: a drag that runs off the end keeps
 * the value against that end rather than undoing itself on the way out. */
static void a_press_jumps_and_a_drag_past_the_end_stops_there(void) {
    cf_ctx *ctx = context_of(true);
    page seen = {0};

    open_stepping(&seen);

    if (ctx == NULL) {
        return;
    }

    step(ctx, &seen);

    const cf_rect bar = bar_rect(ctx);
    const uint32_t box = bar_slot(ctx);
    /* The mark's centre travels from the ninth point of the bar to the hundred and ninety-first,
     * because half of its own width is held back at each end, so the middle of the range sits a
     * hundred points across. */
    const cf_point middle = {bar.x + 100.0f, bar.y + bar.height / 2.0f};

    cf_input(ctx, (cf_event){.type = CF_EVENT_POINTER_DOWN,
                             .position = middle,
                             .button = (uint32_t)CF_POINTER_BUTTON_LEFT});

    CF_CHECK(about(seen.level, 50.0f), "the press moved the number to where the hand landed");
    CF_CHECK(cf_pressed(ctx, cf_node_id(ctx, box)), "and the bar holds the hand");
    CF_CHECK(seen.moves == 1, "once told");

    cf_input(ctx, (cf_event){.type = CF_EVENT_POINTER_MOVE,
                             .position = (cf_point){bar.x + 400.0f, bar.y + 4.0f}});

    CF_CHECK(about(seen.level, 100.0f), "a drag past the end stops at the end");

    cf_input(ctx, (cf_event){.type = CF_EVENT_POINTER_MOVE,
                             .position = (cf_point){bar.x - 40.0f, bar.y + 4.0f}});

    CF_CHECK(about(seen.level, 0.0f), "the same hand run off the other end reads the other end");

    step(ctx, &seen);

    CF_CHECK(about(part_rect(ctx, 0u).width, 0.0f), "and the bar that was laid says so");
    CF_CHECK(about(part_rect(ctx, 1u).x - bar.x, 1.0f),
             "the mark sits at the end it stopped at, inside the bar");
    CF_CHECK(seen.moves == 3, "each move told once, the release alone not a move");

    cf_input(ctx, (cf_event){.type = CF_EVENT_POINTER_UP,
                             .position = (cf_point){bar.x - 40.0f, bar.y + 4.0f},
                             .button = (uint32_t)CF_POINTER_BUTTON_LEFT});

    CF_CHECK(about(seen.level, 0.0f), "a release outside the box changes nothing further");
    CF_CHECK(!cf_pressed(ctx, cf_node_id(ctx, box)), "and the hold ends with it");

    cf_ctx_free(ctx);
}

/* One arrow is one step, counted from the low end rather than from nothing: a range from 2.5 in
 * halves reads 2.5, 3, 3.5 and never 2.75. */
static void the_arrows_take_one_step_counted_from_the_low_end(void) {
    cf_ctx *ctx = context_of(true);
    page seen = {0};

    seen.level = 2.5f;
    seen.low = 2.5f;
    seen.high = 5.5f;
    seen.step = 0.5f;

    if (ctx == NULL) {
        return;
    }

    step(ctx, &seen);
    cf_focus(ctx, cf_node_id(ctx, bar_slot(ctx)));

    cf_input(ctx, (cf_event){.type = CF_EVENT_KEY_DOWN, .key = CF_KEY_RIGHT});

    CF_CHECK(about(seen.level, 3.0f), "right raises the number by the step the page stated");

    cf_input(ctx, (cf_event){.type = CF_EVENT_KEY_DOWN, .key = CF_KEY_LEFT});
    cf_input(ctx, (cf_event){.type = CF_EVENT_KEY_DOWN, .key = CF_KEY_LEFT});

    CF_CHECK(about(seen.level, 2.5f), "and the low end is a stop rather than a slide past");
    CF_CHECK(seen.moves == 2, "a key that moved nothing told nobody");

    cf_input(ctx, (cf_event){.type = CF_EVENT_KEY_DOWN, .key = CF_KEY_UP});

    CF_CHECK(about(seen.level, 3.0f), "up asks the same thing the right arrow does");

    cf_ctx_free(ctx);
}

/* The Page keys take ten steps, and the two ends take the ends. */
static void the_page_keys_and_the_ends_move_the_whole_bar(void) {
    cf_ctx *ctx = context_of(true);
    page seen = {0};

    open_stepping(&seen);

    if (ctx == NULL) {
        return;
    }

    step(ctx, &seen);
    cf_focus(ctx, cf_node_id(ctx, bar_slot(ctx)));

    cf_input(ctx, (cf_event){.type = CF_EVENT_KEY_DOWN, .key = CF_KEY_PAGE_UP});

    CF_CHECK(about(seen.level, 90.0f), "Page Up takes ten steps, and stops short of nothing");

    cf_input(ctx, (cf_event){.type = CF_EVENT_KEY_DOWN, .key = CF_KEY_PAGE_UP});

    CF_CHECK(about(seen.level, 100.0f), "again it lands on the end rather than past it");

    cf_input(ctx, (cf_event){.type = CF_EVENT_KEY_DOWN, .key = CF_KEY_HOME});

    CF_CHECK(about(seen.level, 0.0f), "Home takes the low end");

    cf_input(ctx, (cf_event){.type = CF_EVENT_KEY_DOWN, .key = CF_KEY_END});

    CF_CHECK(about(seen.level, 100.0f), "and End the high one");

    cf_ctx_free(ctx);
}

/* A bar with no step stated is a line of numbers with no rungs, so a key takes a twentieth of the
 * range and a Page key a fifth. */
static void a_bar_with_no_rungs_divides_the_range_by_twenty(void) {
    cf_ctx *ctx = context_of(true);
    page seen = {0};

    seen.level = 0.25f;
    seen.low = 0.0f;
    seen.high = 1.0f;
    seen.step = 0.0f;

    if (ctx == NULL) {
        return;
    }

    step(ctx, &seen);
    cf_focus(ctx, cf_node_id(ctx, bar_slot(ctx)));

    cf_input(ctx, (cf_event){.type = CF_EVENT_KEY_DOWN, .key = CF_KEY_RIGHT});

    CF_CHECK(about(seen.level, 0.30f) && seen.level > 0.299f && seen.level < 0.301f,
             "one arrow is a twentieth of the range");

    cf_input(ctx, (cf_event){.type = CF_EVENT_KEY_DOWN, .key = CF_KEY_PAGE_DOWN});

    CF_CHECK(seen.level > 0.09f && seen.level < 0.11f, "and a Page key a fifth of it");

    cf_ctx_free(ctx);
}

/* An arrow carried with a shell key belongs to the host, which is the rule the page's own arrow
 * walking keeps - and a bar that swallowed Ctrl+Right would take the chord from a page that means
 * it as something else. */
static void a_shell_key_in_the_chord_is_the_hosts_to_keep(void) {
    cf_ctx *ctx = context_of(true);
    page seen = {0};

    open_stepping(&seen);

    if (ctx == NULL) {
        return;
    }

    step(ctx, &seen);
    cf_focus(ctx, cf_node_id(ctx, bar_slot(ctx)));

    cf_input(ctx, (cf_event){.type = CF_EVENT_KEY_DOWN,
                             .key = CF_KEY_RIGHT,
                             .mods = (uint32_t)CF_MOD_CONTROL});
    cf_input(
        ctx,
        (cf_event){.type = CF_EVENT_KEY_DOWN, .key = CF_KEY_HOME, .mods = (uint32_t)CF_MOD_META});

    CF_CHECK(about(seen.level, 40.0f), "a chord with a shell key in it moves nothing");
    CF_CHECK(seen.moves == 0 && seen.edits == 0, "and nobody is told about a key not answered");

    cf_ctx_free(ctx);
}

/* Every move rings the same door a field's typing rings, and a key the bar does not answer leaves
 * it quiet - so a page validating a form is asked once per change and not once per keystroke. */
static void a_move_rings_the_door_the_pages_text_uses(void) {
    cf_ctx *ctx = context_of(true);
    page seen = {0};

    open_stepping(&seen);

    if (ctx == NULL) {
        return;
    }

    step(ctx, &seen);

    const cf_id box = cf_node_id(ctx, bar_slot(ctx));

    cf_focus(ctx, box);
    cf_input(ctx, (cf_event){.type = CF_EVENT_KEY_DOWN, .key = CF_KEY_DOWN});

    CF_CHECK(seen.edits == 1, "the change handler heard the move");
    CF_CHECK(about(seen.level, 35.0f), "and down takes the step off rather than adding it on");
    CF_CHECK(cf_id_equal(seen.last, box), "and the press tell names the bar by its identity");

    cf_input(ctx, (cf_event){.type = CF_EVENT_KEY_DOWN, .key = CF_KEY_ESCAPE});

    CF_CHECK(seen.edits == 1 && seen.moves == 1, "a key the bar has no ask for rings nothing");

    cf_ctx_free(ctx);
}

/* Disabled is the node layer's refusal rather than the widget's, so it reaches both doors the same
 * way it reaches a switch. */
static void a_bar_the_build_switched_off_answers_neither_hand(void) {
    cf_ctx *ctx = context_of(true);
    page seen = {0};

    open_stepping(&seen);
    seen.disabled = true;

    if (ctx == NULL) {
        return;
    }

    step(ctx, &seen);

    const cf_id box = cf_node_id(ctx, bar_slot(ctx));
    const cf_rect bar = bar_rect(ctx);

    cf_focus(ctx, box);

    CF_CHECK(!cf_focused(ctx, box), "a switched-off bar takes no focus");

    cf_input(ctx, (cf_event){.type = CF_EVENT_KEY_DOWN, .key = CF_KEY_END});
    cf_input(ctx, (cf_event){.type = CF_EVENT_POINTER_DOWN,
                             .position = bar_point(&bar, 180.0f),
                             .button = (uint32_t)CF_POINTER_BUTTON_LEFT});

    CF_CHECK(about(seen.level, 40.0f), "and neither hand moves the number it refuses");
    CF_CHECK(seen.moves == 0 && seen.edits == 0, "with nobody told at either door");

    cf_ctx_free(ctx);
}

/* The frame a bridge walks: the number in the words the widget chose, the action a person can take
 * through the keys the bar answers, and no check mark on a box that has two ends rather than one.
 */
static void a_bridge_hears_the_number_and_the_write_it_offers(void) {
    cf_ctx *ctx = context_of(true);
    page seen = {0};

    open_stepping(&seen);

    if (ctx == NULL) {
        return;
    }

    step(ctx, &seen);

    heard said = {0};

    cf_semantic_visit(ctx, hear_the_bar, &said);

    CF_CHECK(said.found, "a bar reaches a bridge that walks the page");
    CF_CHECK(said.value.length == 2u && memcmp(said.value.chars, "40", 2u) == 0,
             "and is announced by the number it holds, not by a word beside it");
    CF_CHECK((said.actions & (uint32_t)CF_SEMANTIC_SET_VALUE) != 0u,
             "offered a value to write, which is the ask a switch never had");
    CF_CHECK((said.actions & (uint32_t)CF_SEMANTIC_SET_FOCUS) != 0u, "and a focus ask");
    CF_CHECK((said.states & (uint32_t)CF_SEMANTIC_CHECKED) == 0u, "and nothing on or off about it");
    CF_CHECK((said.states & (uint32_t)CF_SEMANTIC_FOCUSABLE) != 0u, "and the keyboard reaches it");

    /* A bar with no keys in it is not offering a write nobody can answer. */
    seen.disabled = true;
    step(ctx, &seen);
    said = (heard){0};
    cf_semantic_visit(ctx, hear_the_bar, &said);

    CF_CHECK(said.found, "a switched-off bar is still a bar a bridge hears");
    CF_CHECK((said.actions & (uint32_t)CF_SEMANTIC_SET_VALUE) == 0u,
             "and offers no value to write while it answers nothing");

    cf_ctx_free(ctx);
}

/* A theme paints a bar; it is not one. With no theme the box still takes the width its column
 * hands it and the height the mark asks for, so the same press reads the same number it would off
 * a painted bar - the arithmetic lives in the widget and only the tone comes from the design
 * system. */
static void a_bar_no_theme_painted_still_answers_its_keys(void) {
    cf_ctx *ctx = context_of(false);
    page seen = {0};

    open_stepping(&seen);

    if (ctx == NULL) {
        return;
    }

    step(ctx, &seen);

    const cf_id box = cf_node_id(ctx, bar_slot(ctx));
    const cf_rect bar = bar_rect(ctx);

    CF_CHECK(about(bar.width, 200.0f) && about(bar.height, 18.0f),
             "an unthemed bar is a bar the layout sized, not a point in the corner");

    cf_input(ctx, (cf_event){.type = CF_EVENT_POINTER_DOWN,
                             .position = bar_point(&bar, 100.0f),
                             .button = (uint32_t)CF_POINTER_BUTTON_LEFT});

    CF_CHECK(about(seen.level, 50.0f), "the same hand reads the same number off an unthemed ruler");

    cf_focus(ctx, box);
    cf_input(ctx, (cf_event){.type = CF_EVENT_KEY_DOWN, .key = CF_KEY_END});

    CF_CHECK(about(seen.level, 100.0f), "and the keys move it the way they move a painted one");
    CF_CHECK(seen.moves == 2, "told twice, colour or no colour");

    cf_ctx_free(ctx);
}

/* Every guard the API states has a caller that reaches it. */
static void a_bar_declared_from_nothing_draws_nothing(void) {
    cf_ctx *ctx = context_of(true);

    if (ctx == NULL) {
        return;
    }

    float level = 0.0f;
    cf_node unhanded = cf_slider(ctx, "level", (cf_range){NULL, 0.0f, 1.0f, 0.0f}, NULL, NULL);

    CF_CHECK(cf_slider(NULL, "level", (cf_range){&level, 0.0f, 1.0f, 0.0f}, NULL, NULL).role ==
                 CF_ROLE_NONE,
             "no context answers an empty declaration");
    CF_CHECK(cf_slider(ctx, NULL, (cf_range){&level, 0.0f, 1.0f, 0.0f}, NULL, NULL).role ==
                 CF_ROLE_NONE,
             "no name does the same");
    CF_CHECK(unhanded.role == CF_ROLE_NONE, "and a number nobody holds leaves no bar");
    CF_CHECK(unhanded.handlers.pointer == NULL, "no press to follow");
    CF_CHECK(unhanded.handlers.key == NULL, "no keys to answer");
    CF_CHECK(unhanded.access == CF_ACCESS_NONE, "and nothing for a bridge to hear");

    /* A range whose top sits below its bottom describes nothing, and a bar drawn from it says
     * nothing rather than an arithmetic it cannot keep. */
    cf_node upside = cf_slider(ctx, "level", (cf_range){&level, 10.0f, 2.0f, 1.0f}, NULL, NULL);

    CF_CHECK(upside.role == CF_ROLE_NONE && upside.child_count == 0u,
             "an impossible range answers a declaration that draws nothing");

    cf_ctx_free(ctx);
}

/*
 * The number is content rather than an address. A page that rewrote its float in place has to be
 * marked, or a live region waiting on the box stays silent about the one change the box exists to
 * report; and a frame that rebuilt the same digits has to stay clean, or every rebuilt frame drags
 * the bar's subtree through the layout. The first half is what folding the bytes buys, the second
 * is what the frame arena handing the same address back keeps true - so a case that proved only one
 * of them would leave the other free to break.
 */
static void a_number_rewritten_in_place_is_a_change_the_frame_sees(void) {
    cf_ctx *ctx = context_of(true);
    page seen = {0};

    open_stepping(&seen);

    if (ctx == NULL) {
        return;
    }

    step(ctx, &seen);
    CF_CHECK(cf_dirty(ctx, bar_slot(ctx)), "the bar that just joined is marked");

    step(ctx, &seen);
    CF_CHECK(!cf_dirty(ctx, bar_slot(ctx)), "and a frame that rebuilt the same digits is clean");

    seen.level = 70.0f;
    step(ctx, &seen);
    CF_CHECK(cf_dirty(ctx, bar_slot(ctx)), "while the bar whose number moved in place is not");

    seen.level = 40.0f;
    step(ctx, &seen);

    heard said = {0};

    cf_semantic_visit(ctx, hear_the_bar, &said);
    CF_CHECK(said.value.length == 2u && memcmp(said.value.chars, "40", 2u) == 0,
             "and a bridge asked in that frame hears the number the page holds now");

    cf_ctx_free(ctx);
}

int main(void) {
    printf("widget slider\n");

    CF_RUN(the_bar_is_wide_as_the_number_says);
    CF_RUN(a_bar_nobody_sized_is_still_long_enough_to_aim_at);
    CF_RUN(grabbing_the_mark_leaves_the_number_where_it_was_grabbed);
    CF_RUN(a_press_jumps_and_a_drag_past_the_end_stops_there);
    CF_RUN(the_arrows_take_one_step_counted_from_the_low_end);
    CF_RUN(the_page_keys_and_the_ends_move_the_whole_bar);
    CF_RUN(a_bar_with_no_rungs_divides_the_range_by_twenty);
    CF_RUN(a_shell_key_in_the_chord_is_the_hosts_to_keep);
    CF_RUN(a_move_rings_the_door_the_pages_text_uses);
    CF_RUN(a_bar_the_build_switched_off_answers_neither_hand);
    CF_RUN(a_bridge_hears_the_number_and_the_write_it_offers);
    CF_RUN(a_number_rewritten_in_place_is_a_change_the_frame_sees);
    CF_RUN(a_bar_no_theme_painted_still_answers_its_keys);
    CF_RUN(a_bar_declared_from_nothing_draws_nothing);

    return CF_REPORT();
}
