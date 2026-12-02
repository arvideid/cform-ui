/*
 * Button: the control a press asks for one thing.
 *
 * The box in the panel above is the widget, running: the number its label carries is the
 * count of the presses this page has seen, kept in the state block the context keys by the
 * name below. Writing it here rather than describing it is the point of building the
 * documentation in the framework it documents.
 */
#include "pages.h"

#define PRESS_KEY "cf/site/button"
#define LABEL_BYTES 48u

static void note_press(cf_ctx *ctx, cf_id node, void *user_data) {
    uint32_t *presses = cf_state(ctx, cf_ctx_key(ctx, PRESS_KEY), sizeof *presses);

    (void)node;
    (void)user_data;

    if (presses != NULL) {
        ++*presses;
    }
}

/* The count is read at the build and written between builds, which is the whole of what a
 * page is allowed to hold: a file-scope number would be shared by a second window in the
 * same process, and the frame's own bytes are gone before the reader looks up. */
static cf_node button_demo(cf_ctx *ctx, const site_view *view) {
    const uint32_t *presses = cf_state(ctx, cf_ctx_key(ctx, PRESS_KEY), sizeof *presses);
    char *label = cf_frame_alloc(ctx, LABEL_BYTES);

    if (label == NULL) {
        return (cf_node){.style = cf_style_default()};
    }

    const uint32_t seen = presses != NULL ? *presses : 0u;
    snprintf(label, LABEL_BYTES, "Pressed %u time%s", seen, seen == 1u ? "" : "s");

    const cf_node text = site_text(ctx, view, SITE_FACE_PROSE, view->on_accent, label);

    return cf_button(ctx, PRESS_KEY, note_press, NULL, &text, 1u);
}

static const char *const shown[] = {
    "const cf_node text = cf_label(ctx, cf_string_of(\"Pressed 3 times\"), &fonts,",
    "                              theme->on_ink);",
    "const cf_node press = cf_button(ctx, \"cf/site/button\", note_press, NULL, &text, 1u);",
};

static const char *const stated[] = {
    "static void note_press(cf_ctx *ctx, cf_id node, void *user_data) {",
    "    uint32_t *presses = cf_state(ctx, cf_ctx_key(ctx, \"presses\"), sizeof *presses);",
    "",
    "    if (presses != NULL) {",
    "        ++*presses;",
    "    }",
    "}",
};

static const char *const named[] = {
    "const cf_node icon = cf_image(ctx, \"glyph\", &content);",
    "const cf_node save = cf_button(ctx, \"save\", on_save, path, &icon, 1u);",
    "",
    "save.disabled = true; /* the theme paints the off box and the press answers nothing */",
};

static const char *const words[] = {
    "ctx", "name", "on_press", "user_data", "children", "child_count",
};

static const char *const meanings[] = {
    "The context this frame is being declared into.",
    "The button's name. It is how the next frame finds the same box, so the press count and "
    "the keyboard's place in the page survive a rebuild.",
    "What a press asks for. A click that starts and ends inside the box and Enter or the space "
    "bar on the focused box run the same function, and it is not told which came.",
    "Handed back to the handler unread. A number small enough to fit in a pointer needs no "
    "table to look it up in.",
    "The boxes inside the resting one: a label, an icon, both.",
    "How many boxes that array holds.",
};

cf_node site_page_button(cf_ctx *ctx, const site_view *view) {
    const cf_node usage = site_section(
        ctx, view, "Usage", "usage",
        (cf_node[]){
            site_p(ctx, view,
                   "A button is a box, a name, and the function a press runs. Nothing else is "
                   "required: the theme paints the resting box and the marks for hover, press, "
                   "focus and the switched-off state, and the button declares that it takes the "
                   "keyboard so a Tab can reach it."),
            site_panel(ctx, view, stated, SITE_COUNT(stated)),
            site_p(ctx, view,
                   "The children are what the reader sees, and they are the build's own. A press "
                   "target with no words in it is named by cf_node.name instead, which is what a "
                   "screen reader says and what nothing on the screen shows."),
            site_panel(ctx, view, named, SITE_COUNT(named)),
            site_aside(ctx, view,
                       "A button that holds a value the page reads back asks for nothing: the "
                       "handler is handed the context, so it can find this frame's box by the id "
                       "it was given and read its rect, its pressed state and its state block "
                       "from there."),
        },
        5u);

    const cf_node blocks[] = {
        site_preview(ctx, view, (cf_node[]){button_demo(ctx, view)}, 1u),
        site_panel(ctx, view, shown, SITE_COUNT(shown)),
        usage,
        site_section(ctx, view, "Arguments", "arguments",
                     (cf_node[]){site_pairs(ctx, view, SITE_FACE_MONO, words, meanings,
                                            SITE_COUNT(words), TERM_WIDTH)},
                     1u),
    };

    return site_page(ctx, view, "Button", "button",
                     "Displays a control that does one thing when it is pressed.", blocks,
                     SITE_COUNT(blocks));
}
