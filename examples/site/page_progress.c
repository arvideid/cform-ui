/*
 * Progress: a bar that says how far a piece of the page's work has got.
 *
 * The number the bar below reads is a block of this page's own, and the buttons move it the way a
 * download would: the page is doing the work and the bar is only told. That split is the whole of
 * the control - it takes no press, no key and no focus, so a person can read it and do nothing to
 * it. The second bar is the same number on a page that has stopped, which is the other thing a bar
 * has to be able to say.
 */
#include "pages.h"

#define WORK_KEY "cf/site/progress"
#define SPOKEN_BYTES 48u

/* One tenth of the job, asked for by the button that stands for the work running. The number moves
 * before the frame is built again, so the bar's next declaration reads it and needs nobody to tell
 * it anything. */
static void fetch_another_tenth(cf_ctx *ctx, cf_id bar, void *user_data) {
    float *const done = cf_state(ctx, cf_ctx_key(ctx, WORK_KEY), sizeof *done);

    (void)bar;
    (void)user_data;

    if (done == NULL) {
        return;
    }

    *done += 10.0f;

    if (*done > 100.0f) {
        *done = 100.0f;
    }
}

static void start_again(cf_ctx *ctx, cf_id bar, void *user_data) {
    float *const done = cf_state(ctx, cf_ctx_key(ctx, WORK_KEY), sizeof *done);

    (void)bar;
    (void)user_data;

    if (done != NULL) {
        *done = 0.0f;
    }
}

static cf_node progress_demo(cf_ctx *ctx, const site_view *view) {
    float *const done = cf_state(ctx, cf_ctx_key(ctx, WORK_KEY), sizeof *done);
    char *caption = cf_frame_alloc(ctx, SPOKEN_BYTES);
    /* The stopped bar's number is written fresh each frame instead of kept: a page that has stopped
     * working has nothing to remember, and the bar only reads the number when it is declared. */
    float *held = cf_frame_alloc(ctx, sizeof *held);

    if (done == NULL || caption == NULL || held == NULL) {
        return (cf_node){.style = cf_style_default()};
    }

    *held = 40.0f;

    cf_node running = cf_progress(ctx, WORK_KEY, (cf_range){done, 0.0f, 100.0f, 0.0f});
    cf_node stopped =
        cf_progress(ctx, "cf/site/progress/stopped", (cf_range){held, 0.0f, 100.0f, 0.0f});

    /* A bar paints a number and no words about what it measures, so the sentence a person hears has
     * to be stated by the build - and the stopped one says which work it is standing for too. */
    running.name = cf_string_of("Bytes fetched");
    stopped.name = cf_string_of("Bytes fetched, paused");
    stopped.disabled = true;

    snprintf(caption, SPOKEN_BYTES, "the page's own float reads %g", (double)*done);

    const cf_node line = site_text(ctx, view, SITE_FACE_PROSE, view->aside, caption);
    const cf_node further =
        site_row_button(ctx, view, "cf/site/progress/more", "Fetch another tenth", false, false,
                        fetch_another_tenth, NULL);
    const cf_node restart = site_row_button(ctx, view, "cf/site/progress/again", "Start again",
                                            false, false, start_again, NULL);

    return site_strip(ctx, (cf_node[]){running, line, further, restart, stopped}, 5u);
}

static const char *const shown[] = {
    "float *const done = cf_state(ctx, cf_ctx_key(ctx, \"work\"), sizeof *done);",
    "cf_node bar = cf_progress(ctx, \"work\", (cf_range){done, 0.0f, 100.0f, 0.0f});",
    "bar.name = cf_string_of(\"Bytes fetched\");",
};

static const char *const asked[] = {
    "/* the page moves its own number as its work runs, and asks for the next frame */",
    "*done += finished_bytes * 100.0f / total_bytes;",
    "cf_request_frame(ctx);",
};

static const char *const words[] = {
    "ctx",
    "name",
    "measured",
};

static const char *const meanings[] = {
    "The context this frame is being declared into.",
    "The bar's name, which keys its place across rebuilds. A bar that changes identity between "
    "frames is a new box to the diff, so the frame pays for a build it did not need.",
    "The number and the two ends it is measured between. `value` is the build's own float and the "
    "bar only ever reads it: the fill's share of the bar is `value` less `low` over `high` less "
    "`low`, so a number past either end is drawn at that end. `step` is a keyboard rule and a bar "
    "answers no keyboard, so it is ignored.",
};

cf_node site_page_progress(cf_ctx *ctx, const site_view *view) {
    const cf_node usage = site_section(
        ctx, view, "Usage", "usage",
        (cf_node[]){
            site_p(
                ctx, view,
                "A bar is a number drawn as a width. The number stays the page's - the widget "
                "borrows it for as long as the bar is declared and never writes to it - and the "
                "theme's progress family is what paints the well while the filled part takes the "
                "ink the rest of the page reads by."),
            site_p(
                ctx, view,
                "Work moves a bar from the page's side. Whatever finishes a piece of it changes "
                "the float and asks for the next frame with `cf_request_frame`, which is the only "
                "door a page has for saying that something it holds is mid-motion; a bar nobody "
                "moves costs nothing to keep on the page, because the frame that changed the "
                "number is the only frame that repaints it."),
            site_panel(ctx, view, asked, SITE_COUNT(asked)),
            site_aside(
                ctx, view,
                "A bar a page has stopped is switched off rather than hidden: the build "
                "declares it with `disabled` set, so it keeps its shape, keeps saying its "
                "number to a bridge and steps its well back to the tone every stopped "
                "family in the theme wears. A bar whose work has not started needs no control "
                "at all, and a page that leaves it out is the honest answer."),
        },
        4u);

    const cf_node blocks[] = {
        site_preview(ctx, view, (cf_node[]){progress_demo(ctx, view)}, 1u),
        site_panel(ctx, view, shown, SITE_COUNT(shown)),
        usage,
        site_section(ctx, view, "Arguments", "arguments",
                     (cf_node[]){site_pairs(ctx, view, SITE_FACE_MONO, words, meanings,
                                            SITE_COUNT(words), TERM_WIDTH)},
                     1u),
    };

    return site_page(ctx, view, "Progress", "progress",
                     "Displays how far a piece of the page's work has got, reading a number the "
                     "build owns and answering no hand at all.",
                     blocks, SITE_COUNT(blocks));
}
