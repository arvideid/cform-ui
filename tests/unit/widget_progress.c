#include <math.h>
#include <stdio.h>
#include <string.h>

#include "cf/build.h"
#include "cf/node.h"
#include "cf/paint.h"
#include "cf/widget.h"

#include "cform_test.h"

/*
 * A bar is the one control in the catalog that a person cannot reach: it reports work the page is
 * doing, so it takes the page's number and answers nothing. These cases run real frames through
 * cf_frame_run and read the three things that follow from that - the width the number lays, the
 * number a bridge is handed, and the asks the frame refuses to offer - plus the idle frame a bar
 * that has stopped moving is meant to cost nothing at all.
 */
#define BAR "work"
/* The three tones src/theme/default.c states for this family, written down so a tier can tell the
 * bar's well from a range's track: both are #d4d4d4 today, and a widget that asked for the wrong
 * family would still paint the right grey. The theme tier is what pins these numbers to the table.
 */
#define TRACK_TONE 212u
#define STOPPED_TONE 229u
#define INK_TONE 10u

typedef struct spoken {
    bool found;
    cf_access access;
    cf_string name;
    cf_string value;
    uint32_t states;
    uint32_t actions;
} spoken;

typedef struct page {
    float done;  /* the build's number, moved between frames the way work moves it */
    bool paused; /* the page decided the bar is not to be read as moving */
    int edits;   /* the change door, which a bar that answers nobody must never ring */
} page;

static void counted_the_change(cf_event *event, void *user_data) {
    page *seen = user_data;

    (void)event;
    seen->edits++;
}

static cf_node build_bar(cf_ctx *ctx, void *user_data) {
    page *seen = user_data;
    cf_node bar = cf_progress(
        ctx, BAR, (cf_range){.value = &seen->done, .low = 0.0f, .high = 100.0f, .step = 5.0f});

    /* The words are the page's, as a switch's and a ring's are: the bar carries a number and the
     * sentence saying what it measures belongs to whoever is doing the work. */
    bar.name = cf_string_of("Fetching the archive");
    bar.disabled = seen->paused;
    bar.handlers.change = counted_the_change;
    bar.handlers.change_data = seen;

    cf_style full = cf_style_default();
    full.width = CF_PX(200.0f);
    full.height = CF_PX(120.0f);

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

static cf_command_list step(cf_ctx *ctx, page *seen) {
    cf_command_list stream = {0};

    cf_frame_run(ctx, build_bar, seen, (cf_size){.width = 200.0f, .height = 120.0f}, 1.0f / 60.0f,
                 &stream);

    return stream;
}

/* The same page, measured between one number and itself: the shape the flat-range case is about,
 * spelled as a build rather than as an argument, because a frame has to run over it. */
static cf_node build_flat(cf_ctx *ctx, void *user_data) {
    page *seen = user_data;
    cf_node bar = cf_progress(
        ctx, BAR, (cf_range){.value = &seen->done, .low = 50.0f, .high = 50.0f, .step = 0.0f});

    cf_style full = cf_style_default();
    full.width = CF_PX(200.0f);
    full.height = CF_PX(120.0f);

    return cf_col(ctx, full, &bar, 1u);
}

static cf_command_list step_flat(cf_ctx *ctx, page *seen) {
    cf_command_list stream = {0};

    cf_frame_run(ctx, build_flat, seen, (cf_size){.width = 200.0f, .height = 120.0f}, 1.0f / 60.0f,
                 &stream);

    return stream;
}

/* The last fill painted in one grey, which is the part of the stream a case can point at: the bar's
 * well and the work inside it are the only two boxes on this page that wear a tone at all. */
static bool last_fill(const cf_command_list *stream, uint8_t tone, cf_rect *out) {
    bool found = false;

    for (uint32_t i = 0u; i < stream->count; ++i) {
        const cf_command *command = &stream->commands[i];

        if (command->kind == CF_COMMAND_FILL && command->color.red == tone &&
            command->color.green == tone && command->color.blue == tone) {
            *out = command->rect;
            found = true;
        }
    }

    return found;
}

static uint32_t bar_slot(cf_ctx *ctx) {
    const cf_name key = cf_ctx_key(ctx, BAR);

    return key == CF_NO_NAME ? CF_NO_LINK : cf_slot_named(ctx, key);
}

static void hear_the_bar(const cf_semantic *node, void *user_data) {
    spoken *said = user_data;

    if (node->access != CF_ACCESS_PROGRESS || said->found) {
        return;
    }

    *said = (spoken){.found = true,
                     .access = node->access,
                     .name = node->name,
                     .value = node->value,
                     .states = node->states,
                     .actions = node->actions};
}

static spoken hear(cf_ctx *ctx) {
    spoken said = {0};

    cf_semantic_visit(ctx, hear_the_bar, &said);

    return said;
}

/* The dump line for the bar, which is where the number the export quotes is read from: a line that
 * lost its figure would still walk a bridge past the box. */
static bool exported(cf_ctx *ctx, char *out, size_t capacity, const char *needle) {
    if (!cf_semantic_export(ctx, out, capacity)) {
        CF_CHECK(false, "the page of one bar exports");
        return false;
    }

    return strstr(out, needle) != NULL;
}

/*
 * The bar's whole arithmetic in one claim: the filled part and the room ahead of it take the width
 * in the ratio of the number, inside the well the theme states. No percentage of the bar is written
 * anywhere, so the layout is the only thing that could have worked the quarter out.
 */
static void the_bar_divides_its_width_by_the_number_the_page_holds(void) {
    cf_ctx *ctx = context_of(true);
    page seen = {.done = 25.0f};

    if (ctx == NULL) {
        return;
    }

    cf_command_list stream = step(ctx, &seen);
    cf_rect track = {0};
    cf_rect fill = {0};

    CF_CHECK(last_fill(&stream, TRACK_TONE, &track), "the frame painted the well the theme states");
    CF_CHECK(fabsf(track.width - 200.0f) < 0.5f && fabsf(track.height - 10.0f) < 0.5f,
             "which fills the column it stands in and is as deep as the family says");
    CF_CHECK(last_fill(&stream, INK_TONE, &fill), "and it painted the work in the page's ink");
    CF_CHECK(fabsf(fill.width - (track.width - 2.0f) * 0.25f) < 0.5f,
             "a quarter of the way along, since the number is 25 of a hundred");
    CF_CHECK(fabsf(fill.x - (track.x + 1.0f)) < 0.5f && fabsf(fill.y - (track.y + 1.0f)) < 0.5f,
             "starting inside the well's own edge rather than on top of it");
    CF_CHECK(fabsf(fill.height - (track.height - 2.0f)) < 0.5f,
             "and stretched the depth of the well, so the bar reads as one line");

    cf_ctx_free(ctx);
}

/* The same bar in the shape a page actually drops it into: beside a button, in a row that stretches
 * nothing. Two boxes with no length of their own and a number asking for a quarter of them add up
 * to a bar of no width at all, so the well the theme paints is the only thing that can give the
 * measurement a length. */
static cf_node build_beside(cf_ctx *ctx, void *user_data) {
    page *seen = user_data;
    cf_node bar = cf_progress(
        ctx, BAR, (cf_range){.value = &seen->done, .low = 0.0f, .high = 100.0f, .step = 0.0f});
    cf_style line = cf_style_default();

    line.direction = CF_DIRECTION_ROW;
    line.align_items = CF_ALIGN_START;

    return cf_row(ctx, line, &bar, 1u);
}

static cf_command_list step_beside(cf_ctx *ctx, page *seen) {
    cf_command_list stream = {0};

    cf_frame_run(ctx, build_beside, seen, (cf_size){.width = 240.0f, .height = 40.0f}, 1.0f / 60.0f,
                 &stream);

    return stream;
}

static void a_bar_nobody_sized_still_has_a_well_to_fill(void) {
    page seen = {.done = 25.0f};

    cf_ctx *ctx = context_of(true);

    if (ctx == NULL) {
        return;
    }

    cf_command_list stream = step_beside(ctx, &seen);
    cf_rect track = {0};
    cf_rect fill = {0};

    CF_CHECK(last_fill(&stream, TRACK_TONE, &track), "a page that sized nothing still got a well");
    CF_CHECK(fabsf(track.width - 160.0f) < 0.5f, "at the length the theme states rather than none");
    CF_CHECK(last_fill(&stream, INK_TONE, &fill), "and the work has somewhere to be drawn");
    CF_CHECK(fabsf(fill.width - (track.width - 2.0f) * 0.25f) < 0.5f,
             "a quarter of that length, which is what the number said");

    cf_ctx_free(ctx);
}

/*
 * A page whose measurement ran past the end it stated is drawn and announced at that end, and the
 * bar leaves the number alone: it is the one control here that is never asked to write anything
 * back.
 */
static void a_number_past_the_end_is_drawn_and_heard_at_the_end(void) {
    cf_ctx *ctx = context_of(true);
    page seen = {.done = 140.0f};

    if (ctx == NULL) {
        return;
    }

    cf_command_list stream = step(ctx, &seen);
    cf_rect track = {0};
    cf_rect fill = {0};

    CF_CHECK(last_fill(&stream, TRACK_TONE, &track), "the well is painted");
    CF_CHECK(last_fill(&stream, INK_TONE, &fill), "and so is the work");
    CF_CHECK(fabsf(fill.width - (track.width - 2.0f)) < 0.5f,
             "the whole way across, because a page past its end is at its end");

    char bytes[512];
    CF_CHECK(exported(ctx, bytes, sizeof bytes, "progress '100'"),
             "and the number a person reading the dump gets is the end, not the arithmetic");

    const cf_point centre = (cf_point){track.x + track.width / 2.0f, track.y + track.height / 2.0f};

    cf_input(ctx, (cf_event){.type = CF_EVENT_POINTER_DOWN, .position = centre});
    cf_input(ctx, (cf_event){.type = CF_EVENT_POINTER_UP, .position = centre});
    step(ctx, &seen);

    CF_CHECK(seen.done == 140.0f, "and a hand on the bar left the page's own number alone");
    CF_CHECK(seen.edits == 0, "ringing no change door on the way");

    cf_ctx_free(ctx);
}

/*
 * The other overshoot: a page whose measurement went below the end it stated has not reached it, so
 * the bar is drawn empty and heard at the start. A negative share handed the layout would be a box
 * with a negative claim on the row's width, and the two parts are meant to be one bar's width
 * divided, not an argument.
 */
static void a_number_below_the_end_it_stated_is_drawn_and_heard_at_the_start(void) {
    cf_ctx *ctx = context_of(true);
    page seen = {.done = -20.0f};

    if (ctx == NULL) {
        return;
    }

    cf_command_list stream = step(ctx, &seen);
    cf_rect track = {0};
    cf_rect fill = {0};

    CF_CHECK(last_fill(&stream, TRACK_TONE, &track), "the well is painted");
    CF_CHECK(!last_fill(&stream, INK_TONE, &fill),
             "and the filled part costs no command, being nothing at all");

    char bytes[512];
    CF_CHECK(exported(ctx, bytes, sizeof bytes, "progress '0'"),
             "while the figure a bridge is handed is the start rather than the overshoot");

    cf_ctx_free(ctx);
}

/*
 * Nothing a person does to a bar does anything to the work: the keyboard walks past it, a focus
 * asked for by name is refused, and the asks a bridge is offered are none. This is the claim that
 * keeps a screen reader from being handed a control the page cannot serve.
 */
static void a_bar_answers_no_hand_and_no_keyboard(void) {
    cf_ctx *ctx = context_of(true);
    page seen = {.done = 40.0f};

    if (ctx == NULL) {
        return;
    }

    step(ctx, &seen);

    const cf_id bar = cf_node_id(ctx, bar_slot(ctx));
    CF_CHECK(!cf_id_is_none(bar), "the bar the page keyed is the bar the frame kept");

    cf_input(ctx, (cf_event){.type = CF_EVENT_KEY_DOWN, .key = CF_KEY_TAB});
    step(ctx, &seen);

    CF_CHECK(!cf_focused(ctx, bar),
             "Tab walked past it, since a box that answers no key holds no ring");

    cf_focus(ctx, bar);
    step(ctx, &seen);

    CF_CHECK(!cf_focused(ctx, bar), "and the keyboard asked for directly is refused as well");

    const spoken said = hear(ctx);

    CF_CHECK(said.found, "a bridge still hears the bar, and by the words the page wrote");
    CF_CHECK(said.name.length == strlen("Fetching the archive") &&
                 memcmp(said.name.chars, "Fetching the archive", said.name.length) == 0,
             "which are the name it is announced with");
    CF_CHECK(said.value.length == 2u && memcmp(said.value.chars, "40", 2u) == 0,
             "and the number, as bytes and not as a shape to guess at");
    CF_CHECK(said.actions == 0u, "and it offers no ask: nobody can set how far work has got");
    CF_CHECK((said.states & (uint32_t)CF_SEMANTIC_FOCUSABLE) == 0u,
             "and it says it takes no keyboard, so a bridge does not offer to move there");
    CF_CHECK((said.states & (uint32_t)CF_SEMANTIC_CHECKED) == 0u,
             "and it carries no state a switch's box carries");

    cf_ctx_free(ctx);
}

/*
 * A page that paused its work says so on the bar, and the paused bar both reads and announces as
 * paused: the dump says the word, the bridge hears the state, and the theme's stepped-back well is
 * what gets painted rather than the tone a running bar wears.
 */
static void a_bar_the_page_stopped_off_says_so(void) {
    cf_ctx *ctx = context_of(true);
    page seen = {.done = 60.0f, .paused = true};

    if (ctx == NULL) {
        return;
    }

    cf_command_list stream = step(ctx, &seen);
    cf_rect track = {0};

    CF_CHECK(last_fill(&stream, STOPPED_TONE, &track),
             "the well stepped back to the tone every stopped family wears");
    CF_CHECK(!last_fill(&stream, TRACK_TONE, &track), "and it is not the tone a running bar wears");

    char bytes[512];
    /* The dump prints the border box, so the bar's own rect is the one on its line and the pair of
     * parts laid inside it is two points narrower and shorter. */
    CF_CHECK(exported(ctx, bytes, sizeof bytes, "progress '60' 200x10 disabled"),
             "the dump reads the number and the stop together");
    CF_CHECK(strstr(bytes, "progress '60' 198x8 disabled") == NULL,
             "and it is the box the frame lays, not the content inside it");

    const spoken said = hear(ctx);

    CF_CHECK((said.states & (uint32_t)CF_SEMANTIC_DISABLED) != 0u,
             "and a bridge hears a box the page stopped, not one it never declared");
    CF_CHECK(said.actions == 0u, "which offers no ask either way");

    cf_ctx_free(ctx);
}

/*
 * The idle-frame rule, met by a bar: a page that moved its number gets a frame that changes, and a
 * page that did not gets a frame that changes nothing and keeps the same identity. This is the pair
 * a host sizes its work against - a bar a download rewrites sixty times a second is meant to cost
 * sixty repaints and not sixty rebuilds.
 */
static void a_bar_that_did_not_move_costs_nothing(void) {
    cf_ctx *ctx = context_of(true);
    page seen = {.done = 30.0f};

    if (ctx == NULL) {
        return;
    }

    step(ctx, &seen);

    const uint32_t slot = bar_slot(ctx);
    const cf_id first = cf_node_id(ctx, slot);
    char before[512];
    char after[512];

    CF_CHECK(cf_semantic_export(ctx, before, sizeof before), "the first frame exports");
    step(ctx, &seen);

    CF_CHECK(cf_id_equal(cf_node_id(ctx, bar_slot(ctx)), first),
             "a frame that restated the same number kept the same box");
    CF_CHECK(!cf_dirty(ctx, bar_slot(ctx)), "and the bar says it changed nothing");
    CF_CHECK(cf_semantic_export(ctx, after, sizeof after) && strcmp(before, after) == 0,
             "so the reading a bridge would walk is the reading it already had");

    seen.done = 55.0f;
    cf_command_list stream = step(ctx, &seen);
    cf_rect fill = {0};

    CF_CHECK(cf_dirty(ctx, bar_slot(ctx)), "the frame that moved the number marks the bar");
    CF_CHECK(last_fill(&stream, INK_TONE, &fill), "and painted the work again");
    CF_CHECK(fabsf(fill.width - 198.0f * 0.55f) < 0.5f, "wider, by the same arithmetic");
    CF_CHECK(cf_semantic_export(ctx, after, sizeof after) && strstr(after, "progress '55'") != NULL,
             "and the new number is what the dump and the walk both carry");

    cf_ctx_free(ctx);
}

/*
 * A range with no distance in it is one end written twice, which is a page measuring something that
 * either has finished or has not started. Half a bar would claim work nobody did, so those two
 * shapes are the only answers - and the number below the end is still announced at the end, because
 * the bar reads one clamped figure for both the eye and the bridge.
 */
static void a_range_with_no_distance_in_it_answers_whether_the_page_reached_it(void) {
    cf_ctx *ctx = context_of(true);
    page seen = {.done = 50.0f};

    if (ctx == NULL) {
        return;
    }

    cf_command_list stream = {0};

    cf_frame_run(ctx, build_flat, &seen, (cf_size){.width = 200.0f, .height = 120.0f}, 1.0f / 60.0f,
                 &stream);

    cf_rect fill = {0};

    CF_CHECK(last_fill(&stream, INK_TONE, &fill), "a page standing on the only end is drawn whole");
    CF_CHECK(fabsf(fill.width - 198.0f) < 0.5f, "with nothing left ahead of it to fill");

    seen.done = 49.0f;
    stream = step_flat(ctx, &seen);

    CF_CHECK(!last_fill(&stream, INK_TONE, &fill),
             "and a page short of that end is drawn empty, not half gone");

    char bytes[512];
    CF_CHECK(exported(ctx, bytes, sizeof bytes, "progress '50'"),
             "while the number it is heard at stays the end it stated");

    cf_ctx_free(ctx);
}

/* A page with no design system states its own box, and the bar asks the theme for nothing it cannot
 * do without: the number is still announced, and no well is painted in a tone nobody chose. */
static void a_frame_with_no_theme_paints_no_well_and_still_says_the_number(void) {
    cf_ctx *ctx = context_of(false);
    page seen = {.done = 75.0f};

    if (ctx == NULL) {
        return;
    }

    cf_command_list stream = step(ctx, &seen);
    cf_rect unused = {0};

    CF_CHECK(!last_fill(&stream, TRACK_TONE, &unused) && !last_fill(&stream, INK_TONE, &unused),
             "with no table to read, the bar paints no tones of its own");

    char bytes[512];
    CF_CHECK(exported(ctx, bytes, sizeof bytes, "progress '75'"),
             "and the number the work is at is still the number a bridge is handed");

    cf_ctx_free(ctx);
}

/* Every refusal shape, read off the returned node: a bar that was handed nothing declares no box,
 * no role, no words and no number, so a caller that mistook an argument loses a control rather than
 * drawing a wrong one. */
static void a_bar_that_was_handed_nothing_declares_nothing(void) {
    cf_ctx *ctx = context_of(true);
    float done = 20.0f;
    const cf_range whole = {.value = &done, .low = 0.0f, .high = 100.0f, .step = 0.0f};

    if (ctx == NULL) {
        return;
    }

    const cf_node shapes[] = {
        cf_progress(NULL, BAR, whole),
        cf_progress(ctx, NULL, whole),
        cf_progress(ctx, BAR, (cf_range){.value = NULL, .low = 0.0f, .high = 100.0f, .step = 0.0f}),
        cf_progress(ctx, BAR,
                    (cf_range){.value = &done, .low = 100.0f, .high = 0.0f, .step = 0.0f}),
    };

    for (uint32_t i = 0u; i < sizeof shapes / sizeof shapes[0]; ++i) {
        CF_CHECK(shapes[i].child_count == 0u, "a refused bar declares no halves to lay");
        CF_CHECK(shapes[i].role == CF_ROLE_NONE, "and no family for the theme to style");
        CF_CHECK(shapes[i].access == CF_ACCESS_NONE, "and a bridge hears nothing at all");
        CF_CHECK(shapes[i].value.length == 0u, "with no number written for anyone to read");
    }

    cf_ctx_free(ctx);
}

int main(void) {
    CF_RUN(the_bar_divides_its_width_by_the_number_the_page_holds);
    CF_RUN(a_bar_nobody_sized_still_has_a_well_to_fill);
    CF_RUN(a_number_past_the_end_is_drawn_and_heard_at_the_end);
    CF_RUN(a_number_below_the_end_it_stated_is_drawn_and_heard_at_the_start);
    CF_RUN(a_bar_answers_no_hand_and_no_keyboard);
    CF_RUN(a_bar_the_page_stopped_off_says_so);
    CF_RUN(a_bar_that_did_not_move_costs_nothing);
    CF_RUN(a_range_with_no_distance_in_it_answers_whether_the_page_reached_it);
    CF_RUN(a_frame_with_no_theme_paints_no_well_and_still_says_the_number);
    CF_RUN(a_bar_that_was_handed_nothing_declares_nothing);

    return CF_REPORT();
}
