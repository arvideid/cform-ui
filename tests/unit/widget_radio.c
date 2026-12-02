#include <stdio.h>
#include <string.h>

#include "cf/build.h"
#include "cf/node.h"
#include "cf/paint.h"
#include "cf/widget.h"

#include "cform_test.h"

/*
 * A radio group is one answer held by several boxes, so these cases run the three things that make
 * it differ from a switch: the group is a single Tab stop, the arrows move the answer the page
 * holds and the ring together, and a box that is not the answer cannot be walked onto. Every case
 * runs real frames through cf_frame_run, so the ask the widget makes and the diff that honours it
 * are read the way a page reads them - including the frame in between, which is where the ring
 * moves.
 */
#define GROUP "speed"
#define OPTIONS 3u

typedef struct spoken {
    bool found;
    cf_access access;
    cf_string name;
    uint32_t states;
    uint32_t actions;
} spoken;

typedef struct heard {
    spoken group;
    spoken option[OPTIONS];
    uint32_t radios;
} heard;

typedef struct page {
    int chosen;
    uint32_t count;
    bool off_second; /* the option the page switched off, standing in for an unavailable answer */
    int picks;
    int edits;
    int climbed;
    cf_id last;
    bool saw_ctx;
} page;

static void told(cf_ctx *ctx, cf_id node, void *user_data) {
    page *seen = user_data;

    seen->picks++;
    seen->last = node;
    seen->saw_ctx = ctx != NULL;
}

/* The change door, hung by the build on the option rather than by the widget: this is where a page
 * saves the answer and where a live region is asked to say it out. */
static void edited(cf_event *event, void *user_data) {
    page *seen = user_data;

    (void)event;
    seen->edits++;
}

/* The holder counts the keys that climb past every option to it, which is how a case tells a served
 * arrow from one the group handed back. */
static void climbed_to_the_holder(cf_event *event, void *user_data) {
    page *seen = user_data;

    (void)event;
    seen->climbed++;
}

static void page_open(page *seen) {
    seen->chosen = 1;
    seen->count = OPTIONS;
}

static const char *const captions[OPTIONS] = {"Fastest", "Standard", "Economy"};

/* The key the widget gives one option of one group: the group's name, a slash, the number. Spelled
 * out here rather than asked of the widget, so a scheme that changed quietly fails a case instead
 * of quietly moving the ring somewhere else. */
static cf_name option_key(cf_ctx *ctx, int value) {
    char name[32];

    if (snprintf(name, sizeof name, GROUP "/%d", value) <= 0) {
        return CF_NO_NAME;
    }

    return cf_ctx_key(ctx, name);
}

static uint32_t option_slot(cf_ctx *ctx, int value) {
    const cf_name key = option_key(ctx, value);

    return key == CF_NO_NAME ? CF_NO_LINK : cf_slot_named(ctx, key);
}

static cf_id option_id(cf_ctx *ctx, int value) {
    return cf_node_id(ctx, option_slot(ctx, value));
}

static cf_node build_group(cf_ctx *ctx, void *user_data) {
    page *seen = user_data;
    cf_node options[OPTIONS];
    const uint32_t count = seen->count == 0u ? OPTIONS : seen->count;

    for (uint32_t i = 0u; i < count && i < OPTIONS; ++i) {
        options[i] = cf_radio(ctx, (cf_group){GROUP, &seen->chosen, count}, (int)i, told, seen);
        options[i].name = cf_string_of(captions[i]);
        options[i].disabled = seen->off_second && (int)i == 1;
        options[i].handlers.change = edited;
        options[i].handlers.change_data = seen;
    }

    /* What the options belong to: the container states the group and its words, which is the box a
     * bridge reads the options against. Its key is the group's, so the same name the options hang
     * their keys off is the one a page can find the holder by. */
    cf_style tight = cf_style_default();
    cf_node holder = cf_col(ctx, tight, options, count);

    holder.key = cf_ctx_key(ctx, GROUP);
    holder.access = CF_ACCESS_GROUP;
    holder.name = cf_string_of("Delivery speed");
    holder.handlers.key = climbed_to_the_holder;
    holder.handlers.key_data = seen;

    cf_style full = cf_style_default();
    full.width = CF_PX(200.0f);
    full.height = CF_PX(300.0f);

    return cf_col(ctx, full, &holder, 1u);
}

static bool context_of(cf_ctx *ctx, bool themed) {
    if (!cf_ctx_init(ctx, 64u * 1024u)) {
        CF_CHECK(false, "the context starts");
        return false;
    }

    if (themed) {
        cf_use_theme(ctx, cf_theme_default());
    }

    return true;
}

static cf_command_list step(cf_ctx *ctx, page *seen) {
    cf_command_list stream = {0};
    cf_frame_run(ctx, build_group, seen, (cf_size){.width = 200.0f, .height = 300.0f}, 1.0f / 60.0f,
                 &stream);

    return stream;
}

static void press_key(cf_ctx *ctx, cf_key key, uint32_t mods) {
    cf_input(ctx, (cf_event){.type = CF_EVENT_KEY_DOWN, .key = key, .mods = mods});
}

/* The point a hand would aim at: the middle of the option the frame laid. */
static cf_point option_centre(cf_ctx *ctx, int value) {
    const cf_rect *rect = cf_frame_rect(ctx, option_slot(ctx, value));

    if (rect == NULL) {
        return (cf_point){0.0f, 0.0f};
    }

    return (cf_point){rect->x + rect->width / 2.0f, rect->y + rect->height / 2.0f};
}

static void tap_option(cf_ctx *ctx, int value) {
    const cf_point at = option_centre(ctx, value);

    cf_input(ctx, (cf_event){.type = CF_EVENT_POINTER_DOWN, .position = at});
    cf_input(ctx, (cf_event){.type = CF_EVENT_POINTER_UP, .position = at});
}

static void hear_the_group(const cf_semantic *node, void *user_data) {
    heard *said = user_data;

    if (node->access == CF_ACCESS_GROUP && !said->group.found) {
        said->group = (spoken){.found = true,
                               .access = node->access,
                               .name = node->name,
                               .states = node->states,
                               .actions = node->actions};
        return;
    }

    if (node->access != CF_ACCESS_RADIO || said->radios >= OPTIONS) {
        return;
    }

    said->option[said->radios] = (spoken){.found = true,
                                          .access = node->access,
                                          .name = node->name,
                                          .states = node->states,
                                          .actions = node->actions};
    said->radios++;
}

/* Walks onto the group the way a person does, with one Tab. */
static void tab_into_the_group(cf_ctx *ctx) {
    press_key(ctx, CF_KEY_TAB, 0u);
}

static uint32_t count_marks_in_ink(const cf_command_list *stream) {
    uint32_t seen = 0u;

    for (uint32_t i = 0u; i < stream->count; ++i) {
        const cf_command *command = &stream->commands[i];

        if (command->kind == CF_COMMAND_FILL && command->rect.width == 10.0f &&
            command->color.red == 10u && command->color.green == 10u &&
            command->color.blue == 10u) {
            seen++;
        }
    }

    return seen;
}

static uint32_t count_borders_in_tone(const cf_command_list *stream, uint8_t red) {
    uint32_t seen = 0u;

    for (uint32_t i = 0u; i < stream->count; ++i) {
        const cf_command *command = &stream->commands[i];

        if (command->kind == CF_COMMAND_BORDER && command->rect.width == 20.0f &&
            command->color.red == red && command->color.green == red) {
            seen++;
        }
    }

    return seen;
}

/*
 * The claim a person meets on a platform's own group: several decisions, one stop. Tab lands on the
 * answer the group holds, and the next Tab comes back to that same box - the ring wraps the page,
 * and nothing else in the group is standing in it. Walking between options is the arrows' job.
 */
static void the_group_is_one_stop_and_it_is_the_answer(void) {
    cf_ctx ctx;
    page seen = {0};
    page_open(&seen);

    if (!context_of(&ctx, true)) {
        return;
    }

    step(&ctx, &seen);
    tab_into_the_group(&ctx);

    CF_CHECK(cf_focused(&ctx, option_id(&ctx, 1)), "Tab lands on the group at its answer");

    tab_into_the_group(&ctx);

    CF_CHECK(cf_focused(&ctx, option_id(&ctx, 1)) && !cf_focused(&ctx, option_id(&ctx, 0)) &&
                 !cf_focused(&ctx, option_id(&ctx, 2)),
             "and the next Tab comes back to the same box: no other option of the group is a stop");

    press_key(&ctx, CF_KEY_TAB, (uint32_t)CF_MOD_SHIFT);

    CF_CHECK(cf_focused(&ctx, option_id(&ctx, 1)), "nor does reverse walk onto one");

    cf_focus(&ctx, option_id(&ctx, 0));

    CF_CHECK(!cf_focused(&ctx, option_id(&ctx, 0)),
             "and the ring cannot be put on an option that is not the answer");

    cf_ctx_free(&ctx);
}

/* An arrow moves the number the page holds and asks for the ring in the same breath, so the frame
 * after the key has both: the answer it carries and the keyboard standing on it. */
static void an_arrow_moves_the_choice_and_the_ring_together(void) {
    cf_ctx ctx;
    page seen = {0};
    page_open(&seen);

    if (!context_of(&ctx, true)) {
        return;
    }

    step(&ctx, &seen);
    tab_into_the_group(&ctx);
    press_key(&ctx, CF_KEY_DOWN, 0u);

    CF_CHECK(seen.chosen == 2, "the key moved the page's own number");
    CF_CHECK(seen.picks == 1, "and the caller was told once");
    CF_CHECK(seen.edits == 1, "and the change door rang once");

    step(&ctx, &seen);

    CF_CHECK(cf_focused(&ctx, option_id(&ctx, 2)),
             "the diff that made the new option reachable is the one that hands it the keyboard");
    CF_CHECK(!cf_focused(&ctx, option_id(&ctx, 1)),
             "and the option that gave up the answer gives up the ring");

    cf_ctx_free(&ctx);
}

/* Two arrows in one batch take two steps rather than being swallowed by the box that has not been
 * rebuilt yet, because the walk starts from the page's number and not from the option's own. */
static void two_arrows_in_one_batch_take_two_steps(void) {
    cf_ctx ctx;
    page seen = {0};
    page_open(&seen);

    if (!context_of(&ctx, true)) {
        return;
    }

    step(&ctx, &seen);
    tab_into_the_group(&ctx);
    press_key(&ctx, CF_KEY_DOWN, 0u);
    press_key(&ctx, CF_KEY_DOWN, 0u);

    CF_CHECK(seen.chosen == 0, "the second arrow walked on from the answer the first left");
    CF_CHECK(seen.picks == 2, "and each of them was a choice the page was told about");

    cf_ctx_free(&ctx);
}

/* Wrapping is the whole reason an arrow is not a clamp: from the last option down goes to the
 * first, and from the first up to the last. */
static void the_arrows_wrap_at_either_end(void) {
    cf_ctx ctx;
    page seen = {0};
    page_open(&seen);
    seen.chosen = 2;

    if (!context_of(&ctx, true)) {
        return;
    }

    step(&ctx, &seen);
    tab_into_the_group(&ctx);
    press_key(&ctx, CF_KEY_DOWN, 0u);

    CF_CHECK(seen.chosen == 0, "past the last option the walk starts again at the first");

    press_key(&ctx, CF_KEY_UP, 0u);

    CF_CHECK(seen.chosen == 2, "and before the first it lands on the last");

    cf_ctx_free(&ctx);
}

/* The axis the options run along and its opposite are the same walk: a page may lay its group in a
 * column or a row, and a hand uses whichever arrow is nearer. */
static void either_axis_walks_the_group(void) {
    cf_ctx ctx;
    page seen = {0};
    page_open(&seen);

    if (!context_of(&ctx, true)) {
        return;
    }

    step(&ctx, &seen);
    tab_into_the_group(&ctx);
    press_key(&ctx, CF_KEY_RIGHT, 0u);

    CF_CHECK(seen.chosen == 2, "right takes the one after");

    press_key(&ctx, CF_KEY_LEFT, 0u);

    CF_CHECK(seen.chosen == 1, "and left the one before");

    cf_ctx_free(&ctx);
}

/* Home and End go to the ends without passing over what is between them. */
static void home_and_end_go_to_the_ends(void) {
    cf_ctx ctx;
    page seen = {0};
    page_open(&seen);

    if (!context_of(&ctx, true)) {
        return;
    }

    step(&ctx, &seen);
    tab_into_the_group(&ctx);
    press_key(&ctx, CF_KEY_END, 0u);

    CF_CHECK(seen.chosen == (int)OPTIONS - 1, "End goes to the last option");

    press_key(&ctx, CF_KEY_HOME, 0u);

    CF_CHECK(seen.chosen == 0, "and Home to the first");

    cf_ctx_free(&ctx);
}

/* A press picks the option under the hand, and the ring follows it - so the next arrow continues
 * from what the person pointed at rather than from where Tab had left the keyboard. */
static void a_press_picks_and_the_ring_follows(void) {
    cf_ctx ctx;
    page seen = {0};
    page_open(&seen);

    if (!context_of(&ctx, true)) {
        return;
    }

    step(&ctx, &seen);
    tab_into_the_group(&ctx);
    tap_option(&ctx, 0);

    CF_CHECK(seen.chosen == 0,
             "the release inside an option takes the answer off the one that held it");
    CF_CHECK(seen.picks == 1 && seen.edits == 1, "and one door rang, not both twice");
    CF_CHECK(cf_id_equal(seen.last, option_id(&ctx, 0)),
             "the box is handed as a reference, not as a place in arrays");
    CF_CHECK(seen.saw_ctx, "and the context beside it");

    step(&ctx, &seen);

    CF_CHECK(cf_focused(&ctx, option_id(&ctx, 0)), "and the ring comes with the choice");

    press_key(&ctx, CF_KEY_DOWN, 0u);

    CF_CHECK(seen.chosen == 1, "so the next arrow walks on from what the hand pointed at");

    cf_ctx_free(&ctx);
}

/* A drag that leaves is nobody's answer, and a release the frame laid no box for is the same. */
static void a_release_that_strayed_out_decides_nothing(void) {
    cf_ctx ctx;
    page seen = {0};
    page_open(&seen);

    if (!context_of(&ctx, true)) {
        return;
    }

    step(&ctx, &seen);

    const cf_point at = option_centre(&ctx, 0);

    cf_input(&ctx, (cf_event){.type = CF_EVENT_POINTER_DOWN, .position = at});
    cf_input(&ctx,
             (cf_event){.type = CF_EVENT_POINTER_MOVE, .position = (cf_point){180.0f, 280.0f}});
    cf_input(&ctx, (cf_event){.type = CF_EVENT_POINTER_UP, .position = (cf_point){180.0f, 280.0f}});

    CF_CHECK(seen.chosen == 1, "a hand that left the option decides nothing");
    CF_CHECK(seen.picks == 0 && seen.edits == 0, "and no door rings for it");

    cf_ctx_free(&ctx);
}

/* Picking the answer the group already holds writes the same number: no door rings for a choice
 * that did not change, and the ring is still asked for, because the hand pointed at that option. */
static void picking_the_answer_already_held_rings_no_door(void) {
    cf_ctx ctx;
    page seen = {0};
    page_open(&seen);

    if (!context_of(&ctx, true)) {
        return;
    }

    step(&ctx, &seen);
    tap_option(&ctx, 1);

    CF_CHECK(seen.chosen == 1, "the number the page holds is untouched");
    CF_CHECK(seen.picks == 0, "and nobody is told about a choice that did not happen");
    CF_CHECK(seen.edits == 0, "nor is the change door asked to say the same words twice");

    step(&ctx, &seen);

    CF_CHECK(cf_focused(&ctx, option_id(&ctx, 1)),
             "the hand still lands on the option it pointed at, which is where it already stood");

    cf_ctx_free(&ctx);
}

/* Enter and the space bar ask the box the keyboard stands on for its own number. On a radio that is
 * the answer already, so the press is silent: a person who hits Enter on a group is not being told
 * they changed their mind. */
static void enter_on_the_ring_repeats_the_answer_it_holds(void) {
    cf_ctx ctx;
    page seen = {0};
    page_open(&seen);

    if (!context_of(&ctx, true)) {
        return;
    }

    step(&ctx, &seen);
    tab_into_the_group(&ctx);
    press_key(&ctx, CF_KEY_ENTER, 0u);

    CF_CHECK(seen.chosen == 1, "Enter picks the option the ring stands on, which is the answer");
    CF_CHECK(seen.picks == 0 && seen.edits == 0, "and a pick that changed nothing rings no door");

    press_key(&ctx, CF_KEY_SPACE, 0u);

    CF_CHECK(seen.picks == 0, "the space bar asks the same thing and gets the same silence");

    cf_ctx_free(&ctx);
}

/* The keys the group serves stop at the ring: an arrow that also climbed would move the pane out
 * from under the hand setting the answer. A key the group has no use for climbs on. */
static void the_served_keys_stop_at_the_ring(void) {
    cf_ctx ctx;
    page seen = {0};
    page_open(&seen);

    if (!context_of(&ctx, true)) {
        return;
    }

    step(&ctx, &seen);
    tab_into_the_group(&ctx);
    press_key(&ctx, CF_KEY_DOWN, 0u);
    press_key(&ctx, CF_KEY_UP, 0u);
    press_key(&ctx, CF_KEY_HOME, 0u);
    press_key(&ctx, CF_KEY_END, 0u);

    CF_CHECK(seen.climbed == 0, "not one of the keys the group answers reached the holder");

    press_key(&ctx, CF_KEY_ESCAPE, 0u);

    CF_CHECK(seen.climbed == 1,
             "and a key it has no ask for climbs as though the group were not there");
    CF_CHECK(seen.chosen == OPTIONS - 1, "without moving the answer");

    cf_ctx_free(&ctx);
}

/* A chord with a shell key in it is the host's: the page that bound Ctrl+Down to something keeps
 * it, and the group neither moves its answer nor claims the key. */
static void a_chord_with_a_shell_key_is_the_host_s(void) {
    cf_ctx ctx;
    page seen = {0};
    page_open(&seen);

    if (!context_of(&ctx, true)) {
        return;
    }

    step(&ctx, &seen);
    tab_into_the_group(&ctx);
    press_key(&ctx, CF_KEY_DOWN, (uint32_t)CF_MOD_CONTROL);

    CF_CHECK(seen.chosen == 1, "the group holds no chord, so the answer stays");
    CF_CHECK(seen.picks == 0, "and nothing was picked");
    CF_CHECK(seen.climbed == 1, "and the key is handed up to whoever bound it");

    cf_ctx_free(&ctx);
}

/* An option the page switched off answers no press and no key, and takes no ring: the dispatch
 * climbs past it and `cf_focus` refuses it. An arrow that lands the choice on it therefore moves
 * the answer and loses the keyboard - the ask is refused, and the option that held it has stopped
 * taking it as well, so the hand-back applies and there is nowhere to hand it to. */
static void an_option_switched_off_answers_nothing(void) {
    cf_ctx ctx;
    page seen = {0};
    page_open(&seen);
    seen.chosen = 0;
    seen.off_second = true;

    if (!context_of(&ctx, true)) {
        return;
    }

    step(&ctx, &seen);
    tab_into_the_group(&ctx);

    CF_CHECK(cf_focused(&ctx, option_id(&ctx, 0)),
             "the group's stop is the option that is switched on");

    const cf_point off = option_centre(&ctx, 1);

    cf_input(&ctx, (cf_event){.type = CF_EVENT_POINTER_DOWN, .position = off});

    /* The dispatch climbs past a switched-off box, so the press is booked further up the page and
     * the option never holds a release waiting to be answered. */
    CF_CHECK(!cf_pressed(&ctx, option_id(&ctx, 1)), "a switched-off option books no press");

    cf_input(&ctx, (cf_event){.type = CF_EVENT_POINTER_UP, .position = off});

    CF_CHECK(seen.chosen == 0 && seen.picks == 0,
             "and the release that climbs past it decides nothing");

    press_key(&ctx, CF_KEY_DOWN, 0u);

    CF_CHECK(seen.chosen == 1,
             "the arrow still walks onto it: the group's numbers are the walk, not its reach");

    step(&ctx, &seen);

    CF_CHECK(!cf_focused(&ctx, option_id(&ctx, 1)), "and the ring the widget asked for is refused");
    CF_CHECK(
        !cf_focused(&ctx, option_id(&ctx, 0)),
        "with nowhere to be handed back to, since the option it came from stopped taking it too");

    seen.chosen = 2;
    step(&ctx, &seen);
    tab_into_the_group(&ctx);

    CF_CHECK(cf_focused(&ctx, option_id(&ctx, 2)),
             "and putting the answer back on an option that is switched on brings the stop back");

    cf_ctx_free(&ctx);
}

/* What a bridge is handed: the holder as the group, every option as a radio, the answer marked and
 * reachable, the rest pickable but not standing in the ring's way. */
static void a_bridge_hears_the_group_and_every_option(void) {
    cf_ctx ctx;
    page seen = {0};
    page_open(&seen);

    if (!context_of(&ctx, true)) {
        return;
    }

    step(&ctx, &seen);

    heard said = {0};
    cf_semantic_visit(&ctx, hear_the_group, &said);

    CF_CHECK(said.group.found && said.group.access == CF_ACCESS_GROUP,
             "the box that holds the options is announced as what it is");
    CF_CHECK(said.group.name.length == sizeof("Delivery speed") - 1u,
             "by the words the build gave it");
    CF_CHECK(said.radios == OPTIONS, "and every option of the group reaches the walk");

    CF_CHECK((said.option[1].states & (uint32_t)CF_SEMANTIC_CHECKED) != 0u,
             "the answer says it is the one that is on");
    CF_CHECK((said.option[0].states & (uint32_t)CF_SEMANTIC_CHECKED) == 0u &&
                 (said.option[2].states & (uint32_t)CF_SEMANTIC_CHECKED) == 0u,
             "and the rest say they are not");
    CF_CHECK((said.option[1].states & (uint32_t)CF_SEMANTIC_FOCUSABLE) != 0u,
             "only the answer is a box the keyboard can stand on");
    CF_CHECK((said.option[0].states & (uint32_t)CF_SEMANTIC_FOCUSABLE) == 0u,
             "and the others are not");
    CF_CHECK((said.option[1].actions & (uint32_t)CF_SEMANTIC_SET_FOCUS) != 0u,
             "so a bridge is offered focus only where the frame would grant it");
    CF_CHECK((said.option[0].actions & (uint32_t)CF_SEMANTIC_SET_FOCUS) == 0u,
             "and nowhere it would refuse");
    CF_CHECK((said.option[0].actions & (uint32_t)CF_SEMANTIC_ACTIVATE) != 0u,
             "yet every option can still be picked by the ask a bridge makes on it");
    CF_CHECK(said.option[2].name.length == sizeof("Economy") - 1u,
             "each of them is named by the words beside it, not by the mark");

    cf_ctx_free(&ctx);
}

/* The mark is the answer and nothing else: one dot on the page, in the ink the page is read in,
 * inside the ring the family states - and the chosen ring wears the tone the tier quotes 7.5:1 on.
 */
static void only_the_answer_carries_a_mark(void) {
    cf_ctx ctx;
    page seen = {0};
    page_open(&seen);

    if (!context_of(&ctx, true)) {
        return;
    }

    const cf_command_list stream = step(&ctx, &seen);

    CF_CHECK(count_marks_in_ink(&stream) == 1u,
             "one mark is painted, in the tone only a decision wears");
    CF_CHECK(count_borders_in_tone(&stream, 82u) == 1u,
             "and exactly one ring is edged in the chosen tone");
    CF_CHECK(count_borders_in_tone(&stream, 212u) == OPTIONS - 1u,
             "while the options that are not the answer keep the page's hairline");

    seen.chosen = 0;
    const cf_command_list moved = step(&ctx, &seen);

    CF_CHECK(count_marks_in_ink(&moved) == 1u,
             "the mark does not multiply when the answer moves, it travels");
    CF_CHECK(count_borders_in_tone(&moved, 82u) == 1u, "and so does the edge that says so");

    cf_ctx_free(&ctx);
}

/* A group whose number sits outside its options shows no choice at all: no mark, no stop, and no
 * option claiming to be the answer. The page sees that it lost its answer, which is the point. */
static void a_group_that_lost_its_answer_shows_no_choice(void) {
    cf_ctx ctx;
    page seen = {0};
    page_open(&seen);
    seen.chosen = 9;

    if (!context_of(&ctx, true)) {
        return;
    }

    const cf_command_list stream = step(&ctx, &seen);

    CF_CHECK(count_marks_in_ink(&stream) == 0u, "no option is marked");
    CF_CHECK(count_borders_in_tone(&stream, 82u) == 0u, "and none wears the tone an answer wears");

    tab_into_the_group(&ctx);

    CF_CHECK(!cf_focused(&ctx, option_id(&ctx, 0)) && !cf_focused(&ctx, option_id(&ctx, 1)),
             "and the group offers no stop while it holds no answer");

    heard said = {0};
    cf_semantic_visit(&ctx, hear_the_group, &said);

    CF_CHECK((said.option[0].states & (uint32_t)CF_SEMANTIC_CHECKED) == 0u,
             "a bridge is told no option is on, rather than being left to guess");

    seen.chosen = 2;
    step(&ctx, &seen);
    tab_into_the_group(&ctx);

    CF_CHECK(cf_focused(&ctx, option_id(&ctx, 2)),
             "and the page putting its number back brings the stop with it");

    cf_ctx_free(&ctx);
}

/* The frame a page's own rewrite produces, with the ring standing on the option that stopped being
 * the answer: the keyboard goes back to where it came from, or to nobody. */
static void a_page_that_moved_the_answer_under_the_ring_hands_it_back(void) {
    cf_ctx ctx;
    page seen = {0};
    page_open(&seen);

    if (!context_of(&ctx, true)) {
        return;
    }

    step(&ctx, &seen);
    tab_into_the_group(&ctx);
    press_key(&ctx, CF_KEY_DOWN, 0u);
    step(&ctx, &seen);

    CF_CHECK(cf_focused(&ctx, option_id(&ctx, 2)), "the ring walked with the answer");

    seen.chosen = 0;
    step(&ctx, &seen);

    CF_CHECK(!cf_focused(&ctx, option_id(&ctx, 2)),
             "the option the page took the answer from cannot hold the keyboard either");

    cf_ctx_free(&ctx);
}

/* A theme paints a control; it is not the control. With no design system the group has no size, no
 * tone and no mark painted into it, and the keys still walk the answer exactly as far. */
static void a_group_no_theme_painted_is_still_a_group(void) {
    cf_ctx ctx;
    page seen = {0};
    page_open(&seen);

    if (!context_of(&ctx, false)) {
        return;
    }

    const cf_command_list stream = step(&ctx, &seen);

    CF_CHECK(count_marks_in_ink(&stream) == 0u,
             "the widget lays the mark's box and paints nothing into it: the ink is the page's");

    tab_into_the_group(&ctx);
    press_key(&ctx, CF_KEY_DOWN, 0u);

    CF_CHECK(seen.chosen == 2, "while the arrows still walk the answer");
    CF_CHECK(seen.picks == 1, "and the door still rings once");

    cf_ctx_free(&ctx);
}

/* Every guard the API states has a caller that reaches it: a group handed nothing declares no
 * option, and an option numbered outside its group is the page's mistake rather than the widget's
 * to hide. */
static void a_group_handed_nothing_answers_for_the_missing_page(void) {
    cf_ctx ctx;

    if (!context_of(&ctx, true)) {
        return;
    }

    int chosen = 0;
    const cf_group three = {GROUP, &chosen, 3u};

    CF_CHECK(cf_radio(NULL, three, 0, NULL, NULL).role == CF_ROLE_NONE,
             "no context answers an empty declaration");
    CF_CHECK(cf_radio(&ctx, (cf_group){NULL, &chosen, 3u}, 0, NULL, NULL).role == CF_ROLE_NONE,
             "no group name does the same");
    CF_CHECK(cf_radio(&ctx, (cf_group){GROUP, NULL, 3u}, 0, NULL, NULL).role == CF_ROLE_NONE,
             "and a number nobody holds leaves no radio role");
    CF_CHECK(cf_radio(&ctx, (cf_group){GROUP, &chosen, 0u}, 0, NULL, NULL).role == CF_ROLE_NONE,
             "and so does a group with no options");
    CF_CHECK(cf_radio(&ctx, three, 3, NULL, NULL).role == CF_ROLE_NONE,
             "an option outside its group is refused rather than drawn as somebody's answer");
    CF_CHECK(cf_radio(&ctx, three, -1, NULL, NULL).role == CF_ROLE_NONE,
             "and so is a number below it");

    const cf_node refused = cf_radio(&ctx, three, 9, NULL, NULL);

    CF_CHECK(refused.handlers.key == NULL && refused.handlers.pointer == NULL,
             "a refused option answers no key and no press");
    CF_CHECK(refused.child_count == 0u, "and carries no mark");

    cf_ctx_free(&ctx);
}

/*
 * The ask itself, at the door the node layer owns: a box that only becomes focusable in the diff
 * that reads the ask takes the keyboard, a key that names nothing is spent rather than kept, and
 * one ask cannot be honoured twice.
 */
static void an_ask_is_answered_by_the_frame_after_it(void) {
    cf_ctx ctx;
    page seen = {0};
    page_open(&seen);

    if (!context_of(&ctx, true)) {
        return;
    }

    step(&ctx, &seen);

    cf_focus_key(&ctx, option_key(&ctx, 0));

    CF_CHECK(!cf_focused(&ctx, option_id(&ctx, 0)),
             "an ask does not move the keyboard inside the frame that made it");

    step(&ctx, &seen);

    CF_CHECK(!cf_focused(&ctx, option_id(&ctx, 0)),
             "and the frame that read it still refuses it: the option is not the answer, so it "
             "takes no ring");

    seen.chosen = 0;
    cf_focus_key(&ctx, option_key(&ctx, 0));
    step(&ctx, &seen);

    CF_CHECK(cf_focused(&ctx, option_id(&ctx, 0)),
             "once the declaration says the box takes the keyboard, the ask lands");

    step(&ctx, &seen);
    step(&ctx, &seen);

    CF_CHECK(cf_focused(&ctx, option_id(&ctx, 0)),
             "and the ring stays there on its own, not because the ask is kept");

    cf_focus_key(&ctx, CF_NO_NAME);
    step(&ctx, &seen);

    CF_CHECK(cf_focused(&ctx, option_id(&ctx, 0)), "an empty key asks nothing and unseats nobody");

    cf_ctx_free(&ctx);
}

int main(void) {
    printf("widget radio\n");

    CF_RUN(the_group_is_one_stop_and_it_is_the_answer);
    CF_RUN(an_arrow_moves_the_choice_and_the_ring_together);
    CF_RUN(two_arrows_in_one_batch_take_two_steps);
    CF_RUN(the_arrows_wrap_at_either_end);
    CF_RUN(either_axis_walks_the_group);
    CF_RUN(home_and_end_go_to_the_ends);
    CF_RUN(a_press_picks_and_the_ring_follows);
    CF_RUN(a_release_that_strayed_out_decides_nothing);
    CF_RUN(picking_the_answer_already_held_rings_no_door);
    CF_RUN(enter_on_the_ring_repeats_the_answer_it_holds);
    CF_RUN(the_served_keys_stop_at_the_ring);
    CF_RUN(a_chord_with_a_shell_key_is_the_host_s);
    CF_RUN(an_option_switched_off_answers_nothing);
    CF_RUN(a_bridge_hears_the_group_and_every_option);
    CF_RUN(only_the_answer_carries_a_mark);
    CF_RUN(a_group_that_lost_its_answer_shows_no_choice);
    CF_RUN(a_page_that_moved_the_answer_under_the_ring_hands_it_back);
    CF_RUN(a_group_no_theme_painted_is_still_a_group);
    CF_RUN(a_group_handed_nothing_answers_for_the_missing_page);
    CF_RUN(an_ask_is_answered_by_the_frame_after_it);

    return CF_REPORT();
}
