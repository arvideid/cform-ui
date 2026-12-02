/*
 * Radio: one answer held by a group of options, walked by the arrows rather than by Tab.
 *
 * The three marks below are one control. The answer is a number in a block of this page's own, so
 * picking an option changes something the frame reads back rather than a picture of a state, and
 * the caption beside them is that read. Only the chosen option is a box the keyboard can stand on,
 * which is why one Tab walks into the group and the arrows walk inside it.
 */
#include "pages.h"

#define GROUP_KEY "cf/site/radio"
#define SPOKEN_BYTES 48u
#define OPTION_COUNT 3u

static const char *const speeds[OPTION_COUNT] = {"Fastest", "Standard", "Economy"};

/*
 * The number lives in the keyed block rather than beside the marks, for the reason a switch's bit
 * does: a frame's own bytes are gone before the release that would have read them, and a file-scope
 * int is one answer shared by every window in the process. A block starts zeroed, and zero is the
 * group's first option - a page that wants to begin somewhere else says so after asking.
 */
static cf_node radio_demo(cf_ctx *ctx, const site_view *view) {
    int *const chosen = cf_state(ctx, cf_ctx_key(ctx, GROUP_KEY), sizeof *chosen);
    char *caption = cf_frame_alloc(ctx, SPOKEN_BYTES);

    if (chosen == NULL || caption == NULL) {
        return (cf_node){.style = cf_style_default()};
    }

    cf_node options[OPTION_COUNT];

    for (uint32_t i = 0u; i < OPTION_COUNT; ++i) {
        cf_node mark =
            cf_radio(ctx, (cf_group){GROUP_KEY, chosen, OPTION_COUNT}, (int)i, NULL, NULL);
        /* The mark is a ring and a dot: it carries no words a bridge could read, so the sentence a
         * person hears about it is stated by the build. The label drawn beside it is the page's own
         * and says nothing to anyone who cannot see the page. */
        mark.name = cf_string_of(speeds[i]);

        const cf_node word = site_text(ctx, view, SITE_FACE_PROSE, view->prose, speeds[i]);
        options[i] = site_strip(ctx, (cf_node[]){mark, word}, 2u);
    }

    /* What the options belong to is the box that holds them: the group's words go on the container,
     * which is what a bridge reads the options against. */
    cf_style stack = cf_style_default();
    stack.direction = CF_DIRECTION_COLUMN;
    stack.row_gap = CF_PT(BLOCK_GAP);

    cf_node group = cf_col(ctx, stack, options, OPTION_COUNT);
    group.access = CF_ACCESS_GROUP;
    group.name = cf_string_of("Delivery speed");

    snprintf(caption, SPOKEN_BYTES, "the build's own number reads %d", *chosen);

    const cf_node read = site_text(ctx, view, SITE_FACE_PROSE, view->aside, caption);

    return site_strip(ctx, (cf_node[]){group, read}, 2u);
}

static const char *const shown[] = {
    "int *const chosen = cf_state(ctx, cf_ctx_key(ctx, \"speed\"), sizeof *chosen);",
    "cf_group speed = {\"speed\", chosen, 3};",
    "cf_node mark = cf_radio(ctx, speed, 1, NULL, NULL);",
    "mark.name = cf_string_of(\"Standard\");",
};

static const char *const asked[] = {
    "static void note_speed(cf_ctx *ctx, cf_id option, void *user_data) {",
    "    const char *const setting = user_data;",
    "",
    "    save_setting(setting); /* the number has already moved by the time this runs */",
    "}",
    "",
    "cf_node mark = cf_radio(ctx, speed, 1, note_speed, (void *)\"speed\");",
};

static const char *const words[] = {
    "ctx", "group", "value", "on_pick", "user_data",
};

static const char *const meanings[] = {
    "The context this frame is being declared into.",
    "The group the option belongs to: `name` is what every option of it is keyed under, `chosen` "
    "is the build's own number - read when an option is declared, written when a person moves the "
    "choice - and `count` is how many options the group has. Options are numbered from zero to one "
    "less than that count, and a group whose number sits outside them shows no choice at all until "
    "the page puts it back.",
    "Which of the group's numbers this box is the answer for. The option it matches is the one "
    "that "
    "is marked and the one the keyboard walks onto; the rest are picked by a press or by an arrow "
    "that lands on them.",
    "Who is told the answer moved, or NULL. Picking the option that was already the answer writes "
    "the same number and rings no door, so a handler is never told about a choice that did not "
    "change. A page that reads its own number on the next frame needs nobody to tell it.",
    "Handed back to the handler unread.",
};

cf_node site_page_radio(cf_ctx *ctx, const site_view *view) {
    const cf_node usage = site_section(
        ctx, view, "Usage", "usage",
        (cf_node[]){
            site_p(ctx, view,
                   "A group is a number and the options that number can be. The number is the "
                   "build's - every option borrows it for as long as it is declared - and the "
                   "theme's radio family is what paints the ring while the widget keeps the mark "
                   "that says which ring is the answer."),
            site_p(
                ctx, view,
                "One stop, several decisions: Tab lands on the group at the option that holds "
                "the answer and the next Tab leaves it, because no other option declared that it "
                "takes the keyboard. The arrows do the walking inside the group - up and left "
                "take the one before, down and right the one after, wrapping at either end, and "
                "Home and End go to the ends - and each arrow moves the answer and the ring "
                "together, so the next arrow continues from what the last one landed on."),
            site_panel(ctx, view, asked, SITE_COUNT(asked)),
            site_aside(
                ctx, view,
                "A press picks the option under the hand and Enter picks the one the ring "
                "stands on, which on a group is the answer already - a person who hits "
                "Enter is not being told they changed their mind. Every pick that did change "
                "reports itself through the same door a field's typing does, so a live "
                "region beside the group can say the new answer out."),
        },
        4u);

    const cf_node blocks[] = {
        site_preview(ctx, view, (cf_node[]){radio_demo(ctx, view)}, 1u),
        site_panel(ctx, view, shown, SITE_COUNT(shown)),
        usage,
        site_section(ctx, view, "Arguments", "arguments",
                     (cf_node[]){site_pairs(ctx, view, SITE_FACE_MONO, words, meanings,
                                            SITE_COUNT(words), TERM_WIDTH)},
                     1u),
    };

    return site_page(ctx, view, "Radio", "radio",
                     "Displays one answer held by a group of options, writing it into a number the "
                     "build owns and walking the group with the arrows.",
                     blocks, SITE_COUNT(blocks));
}
