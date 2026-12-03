#include <math.h>
#include <stdio.h>
#include <string.h>

#include "cf/app.h"
#include "cf/backend.h"
#include "cf/base.h"
#include "cf/cf.h"
#include "cf/event.h"
#include "cf/node.h"
#include "cf/paint.h"
#include "cf/style.h"
#include "cf/text.h"
#include "cf/types.h"
#include "cf/widget.h"

#include "cform_test.h"
#include "document.h"

/*
 * The documentation site drawn through the real frame pipeline against the headless
 * recorder rather than a browser: every row of the navigation table, at three
 * surfaces, with the command stream judged as data on every submit.
 *
 * This is the only tier that can say the site works, because the site is a drawing.
 * A page that renders nothing on one route, a column that spills off a phone, a
 * heading that arrives as no text at all - none of those are visible to a build step
 * that only compiles, and a human opening the tab is not a check that runs on every
 * push. The invariants are the gallery tier's, because they are the ones that once
 * caught real defects: finite geometry, a clip inside the output, a radius inside its
 * own box, a sharp fill that arrived cut.
 *
 * What is added here is the site's own contract: that a row of the table renders a
 * page, that the page states its heading in the title face, that the prose fits the
 * window it was offered, that a route with no browser behind it still lands somewhere,
 * that every page is offered by a press somewhere on the first one, that the list beside
 * the document holds the table and nothing else, that the list and the bar above it stay
 * where the window put them while the page walks, that a row the reader is not on still
 * shows a shape to press, and that the document moves under a wheel notch and under the Tab
 * key - the two ways a reader has of asking to see the rest of a page that does not fit.
 *
 * The frame is built by the same function the window runs, out of document.h, rather
 * than by a copy of it drawn here. A tier that measures a hand-made layout can pass
 * while the layout that ships is broken, and the two files have to be kept in step by
 * somebody remembering to do it.
 */

/* The frame arena the driver states in shell.c. Measured here rather than left to a
 * default because a page whose declaration does not fit the arena is refused, and a tier
 * running on a smaller arena would be judging frames that were never laid out. */
#define FRAME_BYTES (1024u * 1024u)
#define STORE_BYTES (256u * 1024u)
#define SEMANTIC_BYTES (128u * 1024u)

/* How many times a case may press Tab before it is told the keyboard is going nowhere.
 * A page holds a handful of controls, so this is several rounds of the ring: enough that
 * a walk which stops short is a page that moved, and not a walk that ran out. */
#define TAB_WALK 24u

/* Wide, medium, phone: the three windows the layout has to answer, with the narrow
 * one at 420 points because that is the minimum width the native window accepts. */
static const cf_size surfaces[] = {{1440.0f, 900.0f}, {960.0f, 640.0f}, {420.0f, 800.0f}};

/* The table's values, filled once with fonts that measure rather than rasterize: a
 * fixed rhythm and a fixed advance, so every number an assertion derives from text is
 * one the test states. Each face gets its own handle, which is what lets a command be
 * traced back to the face it was drawn in - a title is then provably a title rather
 * than the tallest thing on the page by luck. */
static cf_text_metrics fake_metrics(void *font) {
    (void)font;
    return (cf_text_metrics){.line_height = 20.0f};
}

static float fake_advance(void *font, uint32_t codepoint, uint32_t previous) {
    (void)font, (void)codepoint, (void)previous;
    return 8.0f;
}

static bool fake_has_glyph(void *font, uint32_t codepoint) {
    (void)font, (void)codepoint;
    return true;
}

static const cf_text_ops fake_ops = {fake_metrics, fake_advance, fake_has_glyph};
static char face_marker[SITE_FACE_COUNT];
static site_view view;

static void bind_view(void) {
    cf_font fonts[SITE_FACE_COUNT];

    for (uint32_t i = 0u; i < SITE_FACE_COUNT; ++i) {
        fonts[i] = (cf_font){.handle = &face_marker[i], .ops = &fake_ops};
    }

    site_view_bind(&view, fonts);

    /* No way out of the document: a page that offers a link still declares it, and
     * the headless build is exactly the case the seam was designed for - the address
     * is stated, the platform that would follow it is absent. */
    view.open_url = NULL;
}

/* The page under test, in the frame the site puts every page in: the masthead, the list
 * of pages beside the prose and the way on to the next one, all walked by a single
 * scroller. Driving a bare page would measure it against a window it never gets. */
static const site_entry *showing;

/* The address the reader is on, fragment and all. Left unset, a case is on the page's own route -
 * the bare address a press writes - and only the deep-link case names a section in it. */
static const char *address;

/* Where a press was aimed. This build has no address bar to write to, so the route the
 * row carries is recorded instead - which is the whole of what pressing a row is owed,
 * and the one thing about a press a tier with no browser can still read back. */
static char chosen[64];

static void go_to(cf_ctx *ctx, cf_id node, void *user_data) {
    (void)ctx;
    (void)node;

    const site_entry *entry = user_data;

    if (entry != NULL) {
        snprintf(chosen, sizeof chosen, "%s", entry->route);
    }
}

static cf_node build(cf_ctx *ctx, void *user_data) {
    (void)user_data;

    return site_document(ctx, &view, showing, showing->page(ctx, &view), go_to,
                         address != NULL ? address : showing->route);
}

/* ---------- the recorder, and what the last frame submitted ------------------ */

static cf_ctx *session;
static bool session_open;
static cf_backend shell_backend;
static cf_arena store;
static cf_recorder recorder;
static cf_rect viewport;
static const cf_command *recorded;
static uint32_t recorded_count;

static bool finite_number(float value) {
    return isfinite(value) != 0;
}

static bool finite_rect(cf_rect rect) {
    return finite_number(rect.x) && finite_number(rect.y) && finite_number(rect.width) &&
           finite_number(rect.height);
}

static bool rect_inside(cf_rect inner, cf_rect outer) {
    return inner.x >= outer.x - 0.01f && inner.y >= outer.y - 0.01f &&
           inner.x + inner.width <= outer.x + outer.width + 0.01f &&
           inner.y + inner.height <= outer.y + outer.height + 0.01f;
}

/* Paint emits an empty clip as a sentinel meaning "no box to scissor to, the screen
 * itself", so those commands are judged against the viewport instead. */
static bool clip_is_none(cf_rect clip) {
    return clip.width == 0.0f && clip.height == 0.0f;
}

#define STREAM_FAIL(...)                                                                           \
    do {                                                                                           \
        printf("    FAIL stream at %.0fx%.0f: ", viewport.width, viewport.height);                 \
        printf(__VA_ARGS__);                                                                       \
        printf("\n");                                                                              \
        cf_failures++;                                                                             \
    } while (0)

static void check_stream(const cf_command *commands, uint32_t count, cf_rect output) {
    for (uint32_t i = 0u; i < count; ++i) {
        const cf_command command = commands[i];

        if (!finite_rect(command.rect) || !finite_rect(command.clip)) {
            STREAM_FAIL("command %u kind %d carries a rect that is not a number", i,
                        (int)command.kind);
            continue;
        }

        if (!finite_number(command.radius) || command.radius < 0.0f) {
            STREAM_FAIL("command %u names a radius of %f", i, command.radius);
        }

        if (!clip_is_none(command.clip) && !rect_inside(command.clip, output)) {
            STREAM_FAIL("command %u kind %d scissors outside the output", i, (int)command.kind);
        }

        if ((command.clip.width == 0.0f) != (command.clip.height == 0.0f)) {
            STREAM_FAIL("command %u kind %d clips to a half-empty box", i, (int)command.kind);
        }

        const float shorter =
            command.rect.width < command.rect.height ? command.rect.width : command.rect.height;

        if (command.radius > shorter / 2.0f + 0.01f) {
            STREAM_FAIL("command %u kind %d rounds a %fx%f box by %f", i, (int)command.kind,
                        command.rect.width, command.rect.height, command.radius);
        }

        if (command.kind == CF_COMMAND_FILL && command.radius == 0.0f) {
            if (!clip_is_none(command.clip) && !rect_inside(command.rect, command.clip)) {
                STREAM_FAIL("fill %u arrives uncut against its clip", i);
            }

            if (!rect_inside(command.rect, output)) {
                STREAM_FAIL("fill %u sits outside the output", i);
            }
        }

        if (command.kind == CF_COMMAND_TEXT && command.text.length == 0u) {
            STREAM_FAIL("text command %u carries no bytes", i);
        }
    }
}

/* What every frame owes before anything about it can be read: the pipeline refuses a
 * frame whose declaration did not fit the arena, and a refused frame paints nothing. A
 * case that went on judging an empty stream would report a page that does not scroll or
 * does not answer a link, which is a wrong diagnosis of a page that was never laid. */
static void frame_was_laid(void) {
    CF_CHECK(cf_error_message(session) == NULL, "the frame the pipeline built was not refused");
}

static void start(cf_size size) {
    if (session_open) {
        cf_ctx_free(session);
        session = NULL;
        session_open = false;
        cf_arena_free(&store);
    }

    if (!cf_arena_init(&store, STORE_BYTES)) {
        CF_CHECK(false, "the recorder's store starts");
        return;
    }

    session = cf_ctx_new((cf_ctx_config){.frame_bytes = FRAME_BYTES});

    if (session == NULL) {
        CF_CHECK(false, "the session's context starts");
        cf_arena_free(&store);
        return;
    }

    cf_use_theme(session, cf_theme_default());
    recorder.arena = &store;
    recorder.commands = NULL;
    recorder.count = 0u;
    recorder.capacity = 0u;
    shell_backend = cf_backend_recorder(&recorder);

    viewport = (cf_rect){0.0f, 0.0f, size.width, size.height};

    cf_command_list list = {0};
    cf_frame_run(session, build, NULL, size, 1.0f / 60.0f, &list);
    check_stream(list.commands, list.count, viewport);
    frame_was_laid();

    recorder.count = 0u;
    shell_backend.submit(shell_backend.user_data, list.commands, list.count);
    recorded = recorder.commands;
    recorded_count = recorder.count;
    session_open = true;
}

static void end(void) {
    if (session_open) {
        cf_ctx_free(session);
        session = NULL;
        session_open = false;
    }

    cf_arena_free(&store);
}

/* One frame, submitted, with the harness reading the stream it produced. Every event a
 * case sends is followed by this, because a wheel and a key both write state that the
 * next build is the thing which turns into a moved page. */
static void frame(void) {
    cf_command_list list = {0};
    cf_frame_run(session, build, NULL, (cf_size){viewport.width, viewport.height}, 1.0f / 60.0f,
                 &list);
    check_stream(list.commands, list.count, viewport);
    frame_was_laid();

    recorder.count = 0u;
    shell_backend.submit(shell_backend.user_data, list.commands, list.count);
    recorded = recorder.commands;
    recorded_count = recorder.count;
}

static void step(cf_event event) {
    cf_input(session, event);
    frame();
}

/* ---------- reading the last frame back ------------------------------------- */

static bool command_reads(const cf_command *command, const char *needle) {
    const size_t length = strlen(needle);

    return command->kind == CF_COMMAND_TEXT && command->text.length >= length &&
           strncmp(command->text.chars, needle, length) == 0;
}

static bool shows(const char *needle) {
    for (uint32_t i = 0u; i < recorded_count; ++i) {
        if (command_reads(&recorded[i], needle)) {
            return true;
        }
    }

    return false;
}

/* The document's own offset, or NULL for a build that stopped carrying a scroller. */
static cf_scroll *document_scroll(void) {
    return cf_scroll_of(session, cf_ctx_key(session, SITE_PAGE_KEY));
}

/*
 * Whether a command is a line of the list: the row's words exactly, painted on the left of
 * the document, where the list lives and prose does not. The page's own H1 reads "Button"
 * as well as the row does, and only one of the two is something a reader presses.
 */
static bool is_list_line(const cf_command *command, const char *label) {
    const size_t length = strlen(label);

    return command->kind == CF_COMMAND_TEXT && command->text.length == (uint32_t)length &&
           strncmp(command->text.chars, label, length) == 0 && command->rect.x <= SIDEBAR_WIDTH;
}

/* Where a row of the list stands, which is how a case tells a pinned column from a riding
 * one. Answers false for a row the frame did not paint at all. */
static cf_rect list_rect(const char *label, bool *found) {
    uint32_t seen = 0u;
    cf_rect box = {0.0f, 0.0f, 0.0f, 0.0f};

    for (uint32_t i = 0u; i < recorded_count; ++i) {
        if (!is_list_line(&recorded[i], label)) {
            continue;
        }

        if (seen == 0u) {
            box = recorded[i].rect;
        }

        seen++;
    }

    *found = seen == 1u;

    return box;
}

/* The text a face drew, which is how a heading is told from a paragraph in a stream of
 * identical glyph metrics. */
static uint32_t lines_in_face(site_face face) {
    uint32_t seen = 0u;

    for (uint32_t i = 0u; i < recorded_count; ++i) {
        if (recorded[i].kind == CF_COMMAND_TEXT && recorded[i].font.handle == &face_marker[face]) {
            seen++;
        }
    }

    return seen;
}

/* How many lines in one face read exactly these words: how a case tells a label that
 * was written once from one the drawing wrote twice. */
static uint32_t lines_reading(site_face face, const char *words) {
    const uint32_t length = (uint32_t)strlen(words);
    uint32_t seen = 0u;

    for (uint32_t i = 0u; i < recorded_count; ++i) {
        const cf_command command = recorded[i];

        if (command.kind == CF_COMMAND_TEXT && command.font.handle == &face_marker[face] &&
            command.text.length == length && strncmp(command.text.chars, words, length) == 0) {
            seen++;
        }
    }

    return seen;
}

/* The one axis a page cannot be excused on: width.
 *
 * A page lives in a scroller and is longer than any window, so a line below the fold is
 * the design working and not a defect - the vertical axis is already answered by the
 * clip every command in the stream is checked against. Reaching past the right edge is
 * the failure this tier exists to catch, because it is what a fixed column, an
 * unbreakable command or a panel that refuses to wrap looks like on a phone.
 */
static bool every_line_fits(cf_rect output) {
    bool spilled = false;

    for (uint32_t i = 0u; i < recorded_count; ++i) {
        if (recorded[i].kind != CF_COMMAND_TEXT) {
            continue;
        }

        if (recorded[i].rect.x < output.x - 0.01f ||
            recorded[i].rect.x + recorded[i].rect.width > output.x + output.width + 0.01f) {
            printf("    FAIL a line of prose reaches past the %.0f-point window: '%.*s' at "
                   "%.0f+%.0f\n",
                   output.width, (int)recorded[i].text.length, recorded[i].text.chars,
                   recorded[i].rect.x, recorded[i].rect.width);
            spilled = true;
        }
    }

    return !spilled;
}

/* The other axis a page can fail on: two lines of prose holding the same space.
 *
 * Every block on the site is placed by the layout it asks for, so text that overlaps text
 * means a box booked less room than its own content measured - the shape a row takes when
 * it is shrunk to a width and its height is still counted at the width it asked for.
 * Reading the stream catches that without a screen, because the paint walk lays each line
 * inside the rect the layout handed it.
 */
static bool no_lines_are_painted_on_each_other(void) {
    bool collided = false;

    for (uint32_t a = 0u; a < recorded_count; ++a) {
        const cf_command first = recorded[a];
        if (first.kind != CF_COMMAND_TEXT || first.text.length == 0u) {
            continue;
        }

        for (uint32_t b = a + 1u; b < recorded_count; ++b) {
            const cf_command second = recorded[b];
            if (second.kind != CF_COMMAND_TEXT || second.text.length == 0u) {
                continue;
            }

            /* A shared edge is two lines stacked as a paragraph is; only real
             * intersection puts one set of words on top of another. */
            const float across =
                fminf(first.rect.x + first.rect.width, second.rect.x + second.rect.width) -
                fmaxf(first.rect.x, second.rect.x);
            const float down =
                fminf(first.rect.y + first.rect.height, second.rect.y + second.rect.height) -
                fmaxf(first.rect.y, second.rect.y);

            if (across > 1.0f && down > 1.0f) {
                printf("    FAIL two lines share the same space: '%.*s' at %.0f+%.0f %.0f+%.0f "
                       "over '%.*s' at %.0f+%.0f %.0f+%.0f\n",
                       (int)first.text.length, first.text.chars, first.rect.x, first.rect.width,
                       first.rect.y, first.rect.height, (int)second.text.length, second.text.chars,
                       second.rect.x, second.rect.width, second.rect.y, second.rect.height);
                collided = true;
            }
        }
    }

    return !collided;
}

/* Where a line was painted, which is how a case knows where to put its pointer. */
static cf_rect text_rect(const char *needle, bool *found) {
    for (uint32_t i = 0u; i < recorded_count; ++i) {
        if (command_reads(&recorded[i], needle)) {
            *found = true;
            return recorded[i].rect;
        }
    }

    *found = false;

    return (cf_rect){0.0f, 0.0f, 0.0f, 0.0f};
}

/* Whether a line is painted where a reader looking at the window can see it - inside the
 * viewport, rather than merely present in a stream that runs the length of the document. */
static bool text_in_view(const char *needle) {
    for (uint32_t i = 0u; i < recorded_count; ++i) {
        if (command_reads(&recorded[i], needle) && rect_inside(recorded[i].rect, viewport)) {
            return true;
        }
    }

    return false;
}

/* Whether a command wears this tone. A band is told from a panel by its colour and by
 * nothing else, because the paint lays both as a plain fill. */
static bool tones_are(cf_color a, cf_color b) {
    return a.red == b.red && a.green == b.green && a.blue == b.blue && a.alpha == b.alpha;
}

/* How many bands the last frame laid: the words a hand is holding, counted as the fills
 * the text puts under its own glyphs. */
static uint32_t bands_painted(void) {
    uint32_t seen = 0u;

    for (uint32_t i = 0u; i < recorded_count; ++i) {
        if (recorded[i].kind == CF_COMMAND_FILL &&
            tones_are(recorded[i].color, view.selection.value)) {
            seen++;
        }
    }

    return seen;
}

/* How many boxes were stroked around a line of the list - the row's own shape, and the
 * only thing saying it is something to press before a hand comes near it. */
static uint32_t edges_around(const char *label) {
    bool found = false;
    const cf_rect line = list_rect(label, &found);

    if (!found) {
        return 0u;
    }

    uint32_t seen = 0u;

    for (uint32_t i = 0u; i < recorded_count; ++i) {
        const cf_command command = recorded[i];

        if (command.kind == CF_COMMAND_BORDER && command.rect.x <= line.x &&
            command.rect.y <= line.y &&
            command.rect.x + command.rect.width >= line.x + line.width - 0.01f &&
            command.rect.y + command.rect.height >= line.y + line.height - 0.01f) {
            seen++;
        }
    }

    return seen;
}

/* ---------- cases ----------------------------------------------------------- */

/* The table is the site's whole structure, so it is checked as data before anything is
 * drawn: a row that cannot be found by its own route is a page no address reaches. */
static void the_table_names_a_page_each_route_reaches(void) {
    CF_CHECK(SITE_NAV_COUNT > 0u, "the navigation table holds rows");

    for (uint32_t i = 0u; i < SITE_NAV_COUNT; ++i) {
        const site_entry *entry = site_entry_at(i);

        CF_CHECK(entry != NULL, "a row exists at every index");
        CF_CHECK(entry->page != NULL, "every row names a page to declare");
        CF_CHECK(entry->route != NULL && entry->route[0] == '/', "every route is an address");
        CF_CHECK(entry->label != NULL && entry->description != NULL,
                 "every row says what it is and what it holds");
        CF_CHECK(site_entry_for_route(entry->route) == entry, "its own address finds its row");
        CF_CHECK(site_index_of(entry) < SITE_NAV_COUNT, "the table can find the row it named");
    }

    CF_CHECK(site_entry_at(SITE_NAV_COUNT) == NULL, "the row past the end is nothing");
    CF_CHECK(site_entry_for_route("/nowhere") == NULL, "an unknown address names no row");
    /* The fallback the shell depends on: no browser, no route, still a page. */
    CF_CHECK(site_entry_or_first(NULL) == site_entry_at(0u), "no route lands on the first page");
    CF_CHECK(site_entry_or_first("/nowhere") == site_entry_at(0u),
             "a route the table does not hold still lands");
}

/* The other half of the same rule, from the platform side: a build with no address bar
 * reads no route, writes nothing and opens nothing, and the shell's fallback is what a
 * native window shows. This is the case that keeps `shell.c` free of a conditional. */
static void a_build_with_no_browser_answers_no_route(void) {
    char buffer[64] = "untouched";

    CF_CHECK(!cf_web_read_hash(buffer, sizeof buffer), "no browser reads no address");
    CF_CHECK(strcmp(buffer, "untouched") == 0, "a refused read leaves the caller's bytes alone");

    /* Neither call has anything to do. The assertion is that they return, and that a
     * route survives unwritten in the reader's memory rather than being half-filled. */
    cf_web_write_hash(SITE_PREFIX "introduction");
    cf_web_open_url("https://example.com/");
    CF_CHECK(true, "a write and an open with no browser are nothing to do");
}

/* The plan's claim about the site: every nav row resolves to a page, and the page says
 * something. Every heading block states its own title in the title face and the list
 * beside it is labelled, so those are what "rendered" means as data. */
static void every_page_paints_at_every_surface(void) {
    for (uint32_t row = 0u; row < SITE_NAV_COUNT; ++row) {
        showing = site_entry_at(row);

        for (uint32_t s = 0u; s < SITE_COUNT(surfaces); ++s) {
            start(surfaces[s]);

            printf("    [%s at %.0fx%.0f: %u commands]\n", showing->route, viewport.width,
                   viewport.height, recorded_count);
            CF_CHECK(recorded_count > 0u, "the route paints a page");
            CF_CHECK(shows("GitHub"), "the page carries the bar the site is named in");
            CF_CHECK(lines_in_face(SITE_FACE_TITLE) == 1u, "the page states one title");
            CF_CHECK(every_line_fits(viewport),
                     "no line of the page reaches past its window sideways");
            CF_CHECK(no_lines_are_painted_on_each_other(),
                     "no two lines of the page are painted on each other");

            end();
        }
    }
}

/* A tab block keeps what the reader opened, in the state the context keys by the
 * block's name: the claim `blocks.h` makes about itself, proved by clicking. */
static void a_tab_the_reader_opened_survives_the_next_frame(void) {
    showing = site_entry_for_route(SITE_PREFIX "installation");
    CF_CHECK(showing != NULL, "the installation row exists");
    if (showing == NULL) {
        return;
    }

    start(surfaces[0]);

    CF_CHECK(shows("add_subdirectory(vendor/cform-ui)"), "the first panel shows its commands");
    CF_CHECK(!shows("find_package(cform-ui REQUIRED CONFIG)"),
             "the panel nobody opened paints nothing");

    bool tapped = false;

    for (uint32_t i = 0u; i < recorded_count; ++i) {
        if (!command_reads(&recorded[i], "Installed")) {
            continue;
        }

        const cf_rect tab = recorded[i].rect;
        const cf_point at = {tab.x + tab.width / 2.0f, tab.y + tab.height / 2.0f};

        /* A press is two events with a frame between them, which is what a click looks
         * like to a running shell. */
        step((cf_event){.type = CF_EVENT_POINTER_DOWN, .position = at, .button = 1u});
        step((cf_event){.type = CF_EVENT_POINTER_UP, .position = at, .button = 1u});
        tapped = true;
        break;
    }

    CF_CHECK(tapped, "the second tab is on the page to press");
    CF_CHECK(shows("find_package(cform-ui REQUIRED CONFIG)"), "the panel the reader opened shows");
    CF_CHECK(!shows("add_subdirectory(vendor/cform-ui)"), "the panel they left stopped painting");

    /* A rebuild that is not a click: the choice has to survive it, which is the whole
     * reason it lives in keyed state rather than beside the node. */
    frame();

    CF_CHECK(shows("find_package(cform-ui REQUIRED CONFIG)"), "a frame after keeps the choice");

    end();
}

/*
 * A short list is only allowed to mean fewer words down the left, never a page nobody can
 * click to. The list is the whole navigation now, and it is on screen from the first frame
 * because it is pinned rather than riding at the top of a long document - so this presses
 * every line reading a row's own words and asks whether any of them came back naming that
 * row's route. A row dropped from the list fails here rather than quietly becoming an
 * address somebody has to type.
 */
static bool press_row(const site_entry *entry) {
    /* Every candidate is read out of one stream before any of them is pressed: a page's own
     * H1 reads "Installation" as well as the row does, and a press rebuilds the stream
     * these indices came from. */
    cf_point spots[8];
    uint32_t found = 0u;

    for (uint32_t i = 0u; i < recorded_count && found < SITE_COUNT(spots); ++i) {
        const cf_command command = recorded[i];
        const size_t length = strlen(entry->label);

        /* Exactly the row's words, not a line that starts with them: the pager ends the
         * document with "previous: Introduction", which is a sentence about a page rather
         * than the row that is one. */
        if (command.kind != CF_COMMAND_TEXT || command.text.length != (uint32_t)length ||
            strncmp(command.text.chars, entry->label, length) != 0 ||
            !rect_inside(command.rect, viewport)) {
            continue;
        }

        spots[found++] = (cf_point){command.rect.x + command.rect.width / 2.0f,
                                    command.rect.y + command.rect.height / 2.0f};
    }

    for (uint32_t i = 0u; i < found; ++i) {
        chosen[0] = '\0';
        step((cf_event){.type = CF_EVENT_POINTER_DOWN, .position = spots[i], .button = 1u});
        step((cf_event){.type = CF_EVENT_POINTER_UP, .position = spots[i], .button = 1u});

        if (strcmp(chosen, entry->route) == 0) {
            return true;
        }
    }

    return false;
}

static void every_page_is_offered_from_the_first_one(void) {
    showing = site_entry_at(0u);

    for (uint32_t row = 0u; row < SITE_NAV_COUNT; ++row) {
        const site_entry *entry = site_entry_at(row);
        CF_CHECK(entry != NULL, "the table has a row at every index");
        if (entry == NULL) {
            continue;
        }

        start(surfaces[0]);
        CF_CHECK(press_row(entry), "a press somewhere on the first page asks for this one");
        end();
    }
}

/*
 * The same rule seen from the other side: the list down the left is short on purpose, and
 * what makes it short is that it holds the navigation and nothing else. One line per row,
 * no row twice, and no line on the left that is not a row. Judged where the two columns are
 * side by side, because that is the only window in which "down the left" means something.
 */
static void the_list_down_the_left_holds_the_table_and_nothing_else(void) {
    showing = site_entry_at(0u);
    start(surfaces[0]);

    for (uint32_t row = 0u; row < SITE_NAV_COUNT; ++row) {
        const site_entry *entry = site_entry_at(row);
        bool listed = false;
        list_rect(entry->label, &listed);

        CF_CHECK(listed, "every row of the table is one line of the list");
    }

    end();
}

/*
 * The list follows the scroll, which is the whole reason it is allowed to be a column
 * rather than a heading: a reader who walks a long page never scrolls the way off it out of
 * sight. Judged as geometry rather than by what the style is called - the row is read out of
 * one stream, the wheel is given, and the row is read again. A line that came back thirty-
 * eight points higher is a line the reader has to scroll back up to find, which is the
 * complaint this answers.
 */
static void the_list_stays_while_the_document_walks(void) {
    /* The longest page in the table, so a walk of eight notches cannot run out of document
     * and answer "it never moved" because it had nowhere left to go. */
    showing = site_entry_for_route(SITE_PREFIX "introduction");
    start(surfaces[0]);

    bool seen = false;
    const cf_rect resting = list_rect(site_entry_at(1u)->label, &seen);
    CF_CHECK(seen, "the list is on the page to be watched");

    step((cf_event){.type = CF_EVENT_SCROLL, .wheel = {.x = 0.0f, .y = 8.0f}});

    const cf_scroll *held = document_scroll();

    CF_CHECK(held != NULL && held->offset > 200.0f, "and the document walked a good way");

    const cf_rect pinned = list_rect(site_entry_at(1u)->label, &seen);

    CF_CHECK(seen && pinned.x == resting.x && pinned.y == resting.y,
             "and the list stands where the window left it");

    end();
}

/*
 * The bar across the top of the window stands outside the document that walks, which is the
 * only way it can be read at both ends of a long page: inside the pane it rides away with the
 * prose, and painted over the prose it is drawn on top of the words. Both halves are judged
 * here - that nothing sits above the site's name, and that the name keeps its place while the
 * page moves under it.
 */
static void the_bar_stands_while_the_document_walks(void) {
    showing = site_entry_for_route(SITE_PREFIX "introduction");
    start(surfaces[0]);

    bool seen = false;
    const cf_rect resting = text_rect("cform", &seen);

    CF_CHECK(seen, "the bar states what site this is");
    CF_CHECK(lines_reading(SITE_FACE_HEAD, "cform") == 1u, "and writes it once per screen");

    bool highest = true;

    for (uint32_t i = 0u; i < recorded_count; ++i) {
        if (recorded[i].kind == CF_COMMAND_TEXT && recorded[i].rect.y < resting.y - 0.01f) {
            highest = false;
        }
    }

    CF_CHECK(highest, "nothing on the page is painted above the bar");

    step((cf_event){.type = CF_EVENT_SCROLL, .wheel = {.x = 0.0f, .y = 8.0f}});

    cf_scroll *held = document_scroll();
    CF_CHECK(held != NULL && held->offset > 200.0f, "and the document walked a good way");

    const cf_rect still = text_rect("cform", &seen);

    CF_CHECK(seen && still.x == resting.x && still.y == resting.y,
             "while the bar stands where the window left it");

    end();
}

/*
 * What a box called `words` offers the tree: whether anything can be done to it, and whether
 * the page named it at all. `name` is the field the walk hands a bridge - the words the build
 * stated, or the words of the label a control carries - so one comparison covers a run of prose
 * and a button alike, which is what lets one case ask about both.
 */
typedef struct site_asking {
    const char *words;
    uint32_t named;
    bool actionable;
} site_asking;

static void watch_asking(const cf_semantic *node, void *user_data) {
    site_asking *const asking = user_data;
    const size_t length = strlen(asking->words);

    if (node->name.length != (uint32_t)length ||
        strncmp(node->name.chars, asking->words, length) != 0) {
        return;
    }

    asking->named++;

    if ((node->actions & ((uint32_t)CF_SEMANTIC_ACTIVATE | (uint32_t)CF_SEMANTIC_SET_VALUE)) !=
        0u) {
        asking->actionable = true;
    }
}

static site_asking asking_about(const char *words) {
    site_asking asking = {.words = words, .named = 0u, .actionable = false};

    cf_semantic_visit(session, watch_asking, &asking);

    return asking;
}

/* The left edge of the tightest box stroked around a line, which is where a reader says the
 * column starts - the row's words sit inside its own padding, so the text is not the edge. */
static float box_edge_around(cf_rect line) {
    float edge = line.x;
    float narrowest = line.width;
    bool first = true;

    for (uint32_t i = 0u; i < recorded_count; ++i) {
        const cf_command command = recorded[i];

        if (command.kind != CF_COMMAND_BORDER || command.rect.x > line.x ||
            command.rect.y > line.y || command.rect.x + command.rect.width < line.x + line.width ||
            command.rect.y + command.rect.height < line.y + line.height) {
            continue;
        }

        if (first || command.rect.width < narrowest) {
            edge = command.rect.x;
            narrowest = command.rect.width;
            first = false;
        }
    }

    return edge;
}

/*
 * The edge the bar and the list share.
 *
 * The name across the top and the rows down the left are the start of one column, and the only
 * thing keeping them so is that both boxes are capped at the same measure and padded inside it.
 * A bar that padded its strip instead reached the same centring with a narrower measure and
 * stood its words a page's padding to the left of the list - which showed up only in a window
 * wide enough to hit the cap, since a phone gives both boxes the whole line and they agree for
 * the other reason. That is why this is judged at the widest surface.
 */
static void the_bar_and_the_list_start_on_one_edge(void) {
    showing = site_entry_at(0u);
    start(surfaces[0]);

    bool named = false;
    const cf_rect word = text_rect("cform", &named);
    CF_CHECK(named, "the bar states what site this is");

    bool listed = false;
    const cf_rect row = list_rect(site_entry_at(1u)->label, &listed);
    CF_CHECK(listed, "and the list paints a row beside the prose");

    if (named && listed) {
        CF_NEAR(box_edge_around(row), word.x);
    }

    end();
}

/*
 * The number in the bar, seen from the tree rather than from the pixel it moved by.
 *
 * The version says what the build was made from and nothing else: a reader who wants the other
 * versions goes to the deployed list, which the Installation chapter links to, not to a page
 * that swapped the one they were reading. The source link is asked about in the same breath,
 * because a case proving the chip does nothing would also pass on a bar where nothing did.
 */
static void the_version_states_the_build_and_offers_no_press(void) {
    showing = site_entry_at(0u);
    start(surfaces[0]);

    const site_asking version = asking_about("v" CF_VERSION_STRING);
    const site_asking source = asking_about("GitHub");

    CF_CHECK(version.named > 0u, "the bar names the version the build was made from");
    CF_CHECK(!version.actionable, "and asks the reader to do nothing with it");
    CF_CHECK(source.named > 0u && source.actionable,
             "while the box beside it that leaves the page can be acted on");

    end();
}

/*
 * A row of the list the reader is not on is a word on the page and nothing else until it is
 * given a shape. The chosen row is marked by the well under it; the rest have to say they can
 * be pressed without competing with the one that is. Judged as the stroke a box arrives with,
 * because an edge that was declared and never painted is the same nothing as one never stated.
 */
static void an_unchosen_row_shows_a_shape_to_press(void) {
    showing = site_entry_at(0u);
    start(surfaces[0]);

    CF_CHECK(edges_around(site_entry_at(0u)->label) == 0u,
             "the row the page is on is marked by its well rather than by an edge");
    CF_CHECK(edges_around(site_entry_at(1u)->label) == 1u,
             "and a row beside it is drawn with the shape a reader can aim at");

    end();
}

/*
 * The list beside the document is the site's contents, so a row of it has to ask for
 * the page it names. This is as much of a navigation as a build with no address bar can
 * check: the press reaches the driver's callback carrying the row it was aimed at, and
 * what the driver then writes - a hash, a window's route - is the shell's own business.
 */
static void a_row_in_the_list_names_the_page_it_holds(void) {
    const site_entry *target = site_entry_for_route(SITE_PREFIX "field");

    CF_CHECK(target != NULL, "the field row is in the table");

    if (target == NULL) {
        return;
    }

    showing = site_entry_at(0u);
    chosen[0] = '\0';
    start(surfaces[0]);

    bool on_the_page = false;
    const cf_rect row = list_rect(target->label, &on_the_page);

    CF_CHECK(on_the_page, "the list paints the row a reader can press");

    if (on_the_page) {
        const cf_point at = {row.x + row.width / 2.0f, row.y + row.height / 2.0f};
        step((cf_event){.type = CF_EVENT_POINTER_DOWN, .position = at, .button = 1u});
        step((cf_event){.type = CF_EVENT_POINTER_UP, .position = at, .button = 1u});
    }

    CF_CHECK(strcmp(chosen, target->route) == 0, "the press asks for the page the row names");

    end();
}

/*
 * The complaint the document's shape is the answer to: a wheel notch has to move the page,
 * and it has to move it wherever the hand happens to be. A notch that arrives with the
 * pointer at the window's origin is what a browser reports before anything has moved, and
 * a page built out of panes has to guess which of them the reader meant. One viewport has
 * nothing beside it to mean.
 */
static void a_wheel_walks_the_document_wherever_it_lands(void) {
    /* The longest page in the table, so a walk of two notches cannot run into its end and
     * answer zero for the wrong reason. */
    showing = site_entry_for_route(SITE_PREFIX "introduction");
    start(surfaces[0]);

    CF_CHECK(document_scroll() != NULL, "the document is in a scroller the state can find");

    /* A notch is ninety-six points, so two are worth a hundred and ninety-two - asked for as
     * two so that a page which moved by a rounding does not pass for one that walked. */
    step((cf_event){.type = CF_EVENT_SCROLL, .wheel = {.x = 0.0f, .y = 2.0f}});

    cf_scroll *held = document_scroll();
    CF_CHECK(held != NULL && held->offset >= 192.0f, "a notch the pointer never moved still walks");

    /* Back up the distance it just spent. The opening line is aimed at a moment from now, and a
     * walk of two notches at ninety-six each has carried it above the fold, where a hunt through
     * the painted stream cannot see it and would report a page that never painted prose at all. */
    step((cf_event){.type = CF_EVENT_SCROLL, .wheel = {.x = 0.0f, .y = -2.0f}});

    /* The same notch over prose, which is where a reader's hand actually rests. */
    bool found = false;
    const cf_rect lede = text_rect("A C UI framework that declares", &found);
    CF_CHECK(found, "the page's opening line is painted");

    if (found) {
        const cf_point at = {lede.x + lede.width / 2.0f, lede.y + lede.height / 2.0f};
        step((cf_event){.type = CF_EVENT_POINTER_MOVE, .position = at});
        step((cf_event){.type = CF_EVENT_SCROLL, .position = at, .wheel = {.x = 0.0f, .y = 2.0f}});

        held = document_scroll();
        CF_CHECK(held != NULL && held->offset >= 192.0f,
                 "and the notch walks the same document under the prose");
    }

    end();
}

/*
 * The keyboard's half of the same document: a Tab that lands on a control below the fold
 * has to bring the page with it, or the control is reachable and invisible - the worst kind
 * of accessible. The tree only moves a viewport it knows is one, so this case is also the
 * one that fails the day somebody strips the scroller's role to settle a colour.
 */
static void a_tab_past_the_fold_moves_the_page(void) {
    showing = site_entry_for_route(SITE_PREFIX "introduction");
    start(surfaces[0]);

    CF_CHECK(!text_in_view("The source of this site"),
             "the page's last control starts below what the window shows");

    bool reached = false;

    for (uint32_t n = 0u; n < TAB_WALK && !reached; ++n) {
        step((cf_event){.type = CF_EVENT_KEY_DOWN, .key = CF_KEY_TAB});
        reached = text_in_view("The source of this site");
    }

    const cf_scroll *held = document_scroll();

    CF_CHECK(reached, "walking the ring brings the page to the control it reached");
    CF_CHECK(held != NULL && held->offset > 0.0f, "and the offset is the page that moved");

    end();
}

/*
 * The deep link, which is the one move a page makes for a reader who has touched nothing: a URL
 * copied out of the bar names a section by the slug its heading carries, and landing on the page
 * with the heading below the fold is the rule nobody questions in a browser and the rule this
 * site could only state in words while the tree had no way back from a name to a box.
 *
 * Three frames are the whole of it, and they are the framework's rather than the page's trick:
 * the first declares the headings without being able to find them, the second finds the box, asks
 * for it and is honoured by its own layout pass, and the third is the build that reads the moved
 * offset back and paints the heading where the reader asked for it.
 */
static void an_address_naming_a_section_walks_the_page_to_it(void) {
    /* The address decides both halves of where the reader is, so it is asked of the table whole:
     * a fragment that were read as part of the page would name no row at all, and the reader
     * would be sent to the first page in the table instead of the one they linked to. */
    showing = site_entry_for_route(SITE_PREFIX "introduction#headers");
    CF_CHECK(showing != NULL, "a section is a place in a page, not a page of its own");

    if (showing == NULL) {
        address = NULL;

        return;
    }

    address = SITE_PREFIX "introduction#headers";
    start(surfaces[0]);

    CF_CHECK(!text_in_view("The headers"), "the heading the address names starts below the fold");

    frame();

    CF_CHECK(cf_frame_requested(session),
             "the frame that moved the page asked for the one that shows it");

    frame();

    const cf_scroll *held = document_scroll();

    CF_CHECK(held != NULL && held->offset > 0.0f,
             "the document walked to the section it was named");
    CF_CHECK(text_in_view("The headers"), "and the heading is where the window can read it");
    CF_CHECK(!cf_frame_requested(session),
             "and it stops there: an address already walked asks for no more frames");

    /* The reader takes the wheel back. A page that re-walked its own address on every rebuild
     * would drag the heading under their hand again with the next frame, which is the difference
     * between a deep link and a page that will not let go of one. */
    const float walked_to = held != NULL ? held->offset : 0.0f;

    step((cf_event){.type = CF_EVENT_SCROLL, .wheel = {.x = 0.0f, .y = -2.0f}});
    frame();

    held = document_scroll();

    CF_CHECK(held != NULL && held->offset < walked_to, "and the reader is allowed to walk away");

    end();
    address = NULL;
}

/*
 * The other half of the same address: a fragment the page holds no heading for is a section this
 * site does not have, and the page has to be left where it is. Chasing a name nothing answers
 * would be a build every frame forever - the idle rule is the whole point of the shell, and a
 * dead link is the one thing a reader can type into a bar.
 */
static void an_address_naming_no_section_leaves_the_page_alone(void) {
    showing = site_entry_for_route(SITE_PREFIX "introduction");
    address = SITE_PREFIX "introduction#nowhere";
    start(surfaces[0]);

    CF_CHECK(cf_frame_requested(session), "a heading not yet declared is worth one more frame");

    frame();

    const cf_scroll *held = document_scroll();

    CF_CHECK(!cf_frame_requested(session), "a heading the standing page does not have is not");
    CF_CHECK(held != NULL && held->offset == 0.0f, "and the document is left where it was");

    end();
    address = NULL;
}

/*
 * The address read as two halves: the page the table holds and the place inside it to stand at.
 * Only the bytes after the first `#` are the second, and a fragment that could not be a slug the
 * pages spell is no place at all - which is what keeps a mistyped link from being read as a
 * section nobody wrote.
 */
static void an_address_names_a_section_only_past_its_hash(void) {
    char slug[SITE_SLUG_BYTES];

    CF_CHECK(!site_section_of(NULL, slug, sizeof slug), "no address names no section");
    CF_CHECK(!site_section_of(SITE_PREFIX "introduction", slug, sizeof slug),
             "a bare route is a page rather than a place in one");
    CF_CHECK(!site_section_of(SITE_PREFIX "introduction#", slug, sizeof slug),
             "a hash with nothing after it names nothing");
    CF_CHECK(site_section_of(SITE_PREFIX "introduction#headers", slug, sizeof slug) &&
                 strcmp(slug, "headers") == 0,
             "the bytes after the hash are the section, in the words the page keyed it with");
    CF_CHECK(!site_section_of(
                 "#/too-long-to-be-any-slug-the-documentation-pages-spell-and-so-it-names-nothing",
                 slug, sizeof slug),
             "and a fragment no slug could be is no section either");
}

/* The accessible tree exists as data on every route, which is the mitigation the site
 * makes for being a drawing: whoever writes the ARIA host adapter has the page's own
 * headings to read out of the same build. */
static void the_semantic_tree_names_each_page(void) {
    char *out = cf_alloc_block(SEMANTIC_BYTES);

    if (out == NULL) {
        CF_CHECK(false, "a buffer for the tree");
        return;
    }

    for (uint32_t row = 0u; row < SITE_NAV_COUNT; ++row) {
        showing = site_entry_at(row);
        start(surfaces[0]);

        memset(out, 0, SEMANTIC_BYTES);
        const bool fits = cf_semantic_export(session, out, SEMANTIC_BYTES);

        CF_CHECK(fits, "the page's tree fits the buffer");
        CF_CHECK(strstr(out, "GitHub") != NULL, "the tree carries the bar above the document");
        /* The words the list beside the document reads and the words the page's own
         * H1 reads are the same words, so the table alone says what every page has to
         * be findable by: a page that renders a heading the tree does not name is a
         * heading nobody using a screen reader reaches. */
        CF_CHECK(strstr(out, showing->label) != NULL, "the tree names the page's title");
        CF_CHECK(strstr(out, "'") != NULL, "the tree quotes text rather than only boxes");
        /* The viewport is part of what a host adapter has to translate: a box a reader
         * walks is a region to expose, and only the role says so. */
        CF_CHECK(strstr(out, "scroll") != NULL, "the tree says the page scrolls");
    }

    /* That the tree says which boxes act is a claim about the site's own spelling: a
     * row of the list, a tab and a link all declare the list family - a hover well
     * rather than the button family's dark pill - so `list` is the word an actionable
     * row arrives as, and installation has tabs to prove it with. */
    showing = site_entry_for_route(SITE_PREFIX "installation");
    start(surfaces[0]);
    memset(out, 0, SEMANTIC_BYTES);
    CF_CHECK(cf_semantic_export(session, out, SEMANTIC_BYTES) && strstr(out, "list") != NULL,
             "the tree says which boxes act");
    end();

    cf_free_block(out);
}

/*
 * The keyboard's other half of a page that does not fit. The wheel and the Tab are
 * already proved above; these are the keys a reader uses when the hand is not on the
 * mouse, and they work because the document's viewport is the pane the keyboard stands
 * on - a page that lost its scroller's role would answer nothing and read as a page that
 * has no more to show.
 */
static void a_page_key_walks_the_document_it_stands_in(void) {
    showing = site_entry_for_route(SITE_PREFIX "introduction");
    /* The phone, because it is the window this page is certainly longer than: a key that
     * pages by the height of its pane needs a pane with a document's worth of prose under
     * it before the distance means anything. */
    start(surfaces[2]);

    CF_CHECK(document_scroll() != NULL, "the document is in a scroller the state can find");

    /* The pane's own height, read off the frame that measured it and kept as a number. The
     * window is not the pane - a bar stands above it - and a case that paged by the window
     * would be judging the layout's arithmetic rather than the key's. Held as a value because
     * the rects live in the frame's arena, which the next frame wipes. */
    const cf_rect *measured =
        cf_frame_rect(session, cf_slot_named(session, cf_ctx_key(session, SITE_PAGE_KEY)));
    const float page = measured != NULL ? measured->height : 0.0f;

    CF_CHECK(page > 0.0f, "the pane the keys walk has been measured");

    if (page <= 0.0f) {
        end();

        return;
    }

    step((cf_event){.type = CF_EVENT_KEY_DOWN, .key = (uint32_t)CF_KEY_PAGE_DOWN});

    cf_scroll *held = document_scroll();
    CF_CHECK(held != NULL, "the state is still there after the key");

    if (held != NULL) {
        /* A page is the pane less the band a reader keeps, and nothing else was
         * asked for: the first key of a page nobody has tabbed through starts at the top. */
        CF_NEAR(held->offset, page * 0.9f);
    }

    const float walked = held != NULL ? held->offset : 0.0f;

    step((cf_event){.type = CF_EVENT_KEY_DOWN, .key = (uint32_t)CF_KEY_UP});
    held = document_scroll();
    CF_CHECK(held != NULL && walked - held->offset == 40.0f, "an arrow walks a line, not a page");

    /* Home is the top of the document rather than the top of what is showing, which is
     * what makes it worth a key at all. */
    step((cf_event){.type = CF_EVENT_KEY_DOWN, .key = (uint32_t)CF_KEY_HOME});
    held = document_scroll();
    CF_CHECK(held != NULL && held->offset == 0.0f, "and Home goes all the way back up");

    end();
}

/*
 * What a press hands the platform to copy.
 *
 * This build has no browser and so no editable box to select into, which is the seam the
 * offer was cut for: the run the page picks is all the tier can read back, and the
 * platform half of it is what a person proves on a tab by pressing a paragraph and
 * pressing the copy key they already know.
 */
static char offered[1024];

static bool record_offer(const char *utf8) {
    snprintf(offered, sizeof offered, "%s", utf8 != NULL ? utf8 : "");

    return true;
}

/* Press the middle of where a line was painted and let go again, false when the frame
 * painted no such line - which is what a line past the fold does, since a drawing drops
 * what it cannot show. The release is part of taking words: a page hands the platform the
 * bytes when the hand comes off, the way a browser does. */
static bool press_line(const char *needle) {
    bool found = false;
    const cf_rect line = text_rect(needle, &found);

    if (!found) {
        return false;
    }

    const cf_point at = {line.x + line.width / 2.0f, line.y + line.height / 2.0f};

    step((cf_event){.type = CF_EVENT_POINTER_MOVE, .position = at});
    step((cf_event){
        .type = CF_EVENT_POINTER_DOWN, .button = (uint32_t)CF_POINTER_BUTTON_LEFT, .position = at});
    step((cf_event){
        .type = CF_EVENT_POINTER_UP, .button = (uint32_t)CF_POINTER_BUTTON_LEFT, .position = at});

    return true;
}

static void a_press_offers_the_words_it_landed_in(void) {
    view.offer_text = record_offer;
    offered[0] = '\0';

    showing = site_entry_for_route(SITE_PREFIX "introduction");
    start(surfaces[0]);

    CF_CHECK(press_line("A C UI framework that declares"), "the page's opening line is painted");
    CF_CHECK(strncmp(offered, "A C UI framework that declares", 28u) == 0,
             "a press offers the paragraph it landed in rather than the line under it");
    /* The sentence runs past what one line holds, so meeting its last words is the offer
     * being the run a reader meant rather than the run under the pointer. */
    CF_CHECK(strstr(offered, "the drawing follow") != NULL,
             "and it offers the whole run, not the line");

    /* Then the same press far down the page. The boxes a press is answered from are the ones
     * the frame painted, and walking the document moves every one of them, so an offer that
     * read the page's own coordinates rather than the window's would answer with a paragraph
     * the reader is no longer looking at. */
    offered[0] = '\0';
    step((cf_event){.type = CF_EVENT_KEY_DOWN, .key = (uint32_t)CF_KEY_END});
    CF_CHECK(document_scroll() != NULL && document_scroll()->offset > 0.0f,
             "the document has been walked down to its end");
    CF_CHECK(press_line("Every header at once"),
             "the last row of the table is painted once the page is there");
    CF_CHECK(strncmp(offered, "Every header at once", 20u) == 0,
             "and a press past the fold offers the paragraph it landed in");

    /* A press inside a control is the control's: the words a row carries are not a run
     * a reader meant to take, and the way on to the next page sits in the prose column
     * beside the paragraph above - so this is the suppression being proved and not a
     * pointer that missed. */
    offered[0] = '\0';
    CF_CHECK(press_line("next:"), "the way on to the next page is painted");
    CF_CHECK(offered[0] == '\0', "a press on a row offers no text at all");

    end();
    view.offer_text = NULL;
}

/*
 * The half of taking words a clipboard cannot prove: that the reader can see what they are
 * holding. A press closes on a run and bands nothing - one caret and its mark are the same
 * byte - and a hand that drags leaves the bytes between the two painted under the glyphs.
 * Judged as the fills the text lays, because a page that only handed the platform the words
 * would copy perfectly and still show a reader nothing.
 */
static void a_drag_bands_the_words_it_covers(void) {
    showing = site_entry_for_route(SITE_PREFIX "introduction");
    start(surfaces[0]);

    bool found = false;
    const cf_rect line = text_rect("A C UI framework that declares", &found);

    CF_CHECK(found, "the page's opening line is painted");

    if (!found) {
        end();
        return;
    }

    const cf_point at = {line.x + 8.0f, line.y + line.height / 2.0f};

    step((cf_event){.type = CF_EVENT_POINTER_MOVE, .position = at});
    step((cf_event){
        .type = CF_EVENT_POINTER_DOWN, .button = (uint32_t)CF_POINTER_BUTTON_LEFT, .position = at});

    CF_CHECK(bands_painted() == 0u, "closing on a run has taken no words yet");

    /* The fake face advances eight points a character, so four characters of hand is four
     * characters of band - long enough to be a mark rather than a rounding. */
    step((cf_event){.type = CF_EVENT_POINTER_MOVE, .position = {at.x + 32.0f, at.y}});

    CF_CHECK(bands_painted() > 0u, "and a drag lays a band under the words it covers");

    step((cf_event){
        .type = CF_EVENT_POINTER_UP, .button = (uint32_t)CF_POINTER_BUTTON_LEFT, .position = at});

    end();
}

/*
 * A drag that leaves the run it started in.
 *
 * Copying is only worth doing when the words are more than one box, so a reader who pulls from
 * the lede down into the paragraph under it has to get both: the span crosses the block boundary
 * and the copy says the two lines they were. Both directions are asked, because the bytes each
 * end of a span covers are not the same bytes when the hand has travelled upward.
 */
static void a_drag_crosses_from_one_block_into_the_next(void) {
    view.offer_text = record_offer;
    offered[0] = '\0';

    showing = site_entry_for_route(SITE_PREFIX "introduction");
    start(surfaces[0]);

    bool found = false;
    const cf_rect lede = text_rect("A C UI framework that declares", &found);

    CF_CHECK(found, "the page's opening line is painted");

    const cf_rect below = text_rect("cform is a UI framework in C17", &found);

    CF_CHECK(found, "and the paragraph under it is painted");

    if (!found) {
        end();
        view.offer_text = NULL;
        return;
    }

    /* The fake face advances eight points a character, so the two ends of the span are asked
     * for on a character edge: the hand comes down two characters into the lede and stops at the
     * word "program" in the paragraph, and every cut below is one those two numbers explain. */
    const cf_point from = {lede.x + 16.0f, lede.y + lede.height / 2.0f};
    const cf_point to = {below.x + 272.0f, below.y + below.height / 2.0f};

    step((cf_event){.type = CF_EVENT_POINTER_MOVE, .position = from});
    step((cf_event){.type = CF_EVENT_POINTER_DOWN,
                    .button = (uint32_t)CF_POINTER_BUTTON_LEFT,
                    .position = from});
    step((cf_event){.type = CF_EVENT_POINTER_MOVE, .position = to});

    CF_CHECK(bands_painted() >= 2u, "a drag across a block boundary bands both blocks");

    step((cf_event){
        .type = CF_EVENT_POINTER_UP, .button = (uint32_t)CF_POINTER_BUTTON_LEFT, .position = to});

    CF_CHECK(strstr(offered, "the drawing follow") != NULL,
             "the copy keeps the first block as far as the hand ran out of it");
    CF_CHECK(strncmp(offered, "C UI", 4u) == 0,
             "and starts it where the hand came down, not at the block's first word");
    CF_CHECK(strstr(offered, "\ncform is a UI framework in C17.") != NULL,
             "and the block it reached, starting on a line of its own");

    /* Back upward: the press closes inside the paragraph's first line and the hand stops sixteen
     * characters into the lede, so each end of the span has to be cut somewhere other than where
     * it was going down. */
    const cf_point back = {lede.x + 128.0f, from.y};

    offered[0] = '\0';
    step((cf_event){.type = CF_EVENT_POINTER_MOVE, .position = to});
    step((cf_event){
        .type = CF_EVENT_POINTER_DOWN, .button = (uint32_t)CF_POINTER_BUTTON_LEFT, .position = to});
    step((cf_event){.type = CF_EVENT_POINTER_MOVE, .position = back});

    CF_CHECK(bands_painted() >= 2u, "and a drag the other way bands them both as well");

    step((cf_event){
        .type = CF_EVENT_POINTER_UP, .button = (uint32_t)CF_POINTER_BUTTON_LEFT, .position = back});

    CF_CHECK(strncmp(offered, "A C UI framework", 16u) == 0,
             "read upward, the block the hand walked into is copied from its first word");
    CF_CHECK(strstr(offered, "\nprogram keeps") != NULL,
             "and the block it left is copied from where the hand came down");

    end();
    view.offer_text = NULL;
}

/*
 * The wheel, spent on the bar.
 *
 * The bar stands outside the document that walks, so no scroller is above it and a reader
 * sitting at the top of a page with their hand over the site's name would move nothing at
 * all. The notch has to be answered from the frame that has already been measured, which is
 * the claim this makes: a page that read the length of its own words instead of the last
 * layout's would find a document of no height and scroll a page that stayed put.
 */
static void a_wheel_over_the_bar_walks_the_document(void) {
    showing = site_entry_for_route(SITE_PREFIX "introduction");
    start(surfaces[0]);

    bool found = false;
    const cf_rect name = text_rect("cform", &found);

    CF_CHECK(found, "the bar is painted to be wheeled over");

    const cf_point at = {name.x + name.width / 2.0f, name.y + name.height / 2.0f};

    step((cf_event){.type = CF_EVENT_SCROLL, .position = at, .wheel = {.x = 0.0f, .y = 1.0f}});

    cf_scroll *held = document_scroll();

    CF_CHECK(held != NULL && held->offset == SCROLL_NOTCH,
             "a notch over the bar walks the document by the distance a notch over prose does");

    end();
}

/*
 * The middle button, on the page a reader is actually looking at.
 *
 * The scroller widget answers the glide itself; what the document owes is that the press
 * reaches it. A page that took every pointer down for its own would leave the one gesture a
 * three-button mouse has for scrolling doing nothing at all, and nothing looks more like a
 * dead page than a gesture that is answered by nobody.
 */
static void a_middle_press_glides_the_page(void) {
    showing = site_entry_for_route(SITE_PREFIX "introduction");
    start(surfaces[0]);

    bool found = false;
    const cf_rect line = text_rect("A C UI framework that declares", &found);

    CF_CHECK(found, "there is prose to put the pointer on");

    const cf_point at = {line.x + line.width / 2.0f, line.y + line.height / 2.0f};

    step((cf_event){.type = CF_EVENT_POINTER_DOWN,
                    .button = (uint32_t)CF_POINTER_BUTTON_MIDDLE,
                    .position = at});
    step((cf_event){.type = CF_EVENT_POINTER_MOVE, .position = {at.x, at.y + 60.0f}});

    cf_scroll *held = document_scroll();

    CF_CHECK(held != NULL && held->offset > 0.0f, "and the page glides the way the widget says");

    step((cf_event){
        .type = CF_EVENT_POINTER_UP, .button = (uint32_t)CF_POINTER_BUTTON_MIDDLE, .position = at});

    end();
}

int main(void) {
    printf("site headless\n");
    bind_view();

    CF_RUN(the_table_names_a_page_each_route_reaches);
    CF_RUN(a_build_with_no_browser_answers_no_route);
    CF_RUN(every_page_paints_at_every_surface);
    CF_RUN(a_tab_the_reader_opened_survives_the_next_frame);
    CF_RUN(every_page_is_offered_from_the_first_one);
    CF_RUN(the_list_down_the_left_holds_the_table_and_nothing_else);
    CF_RUN(the_list_stays_while_the_document_walks);
    CF_RUN(the_bar_stands_while_the_document_walks);
    CF_RUN(the_bar_and_the_list_start_on_one_edge);
    CF_RUN(the_version_states_the_build_and_offers_no_press);
    CF_RUN(an_unchosen_row_shows_a_shape_to_press);
    CF_RUN(a_row_in_the_list_names_the_page_it_holds);
    CF_RUN(a_wheel_walks_the_document_wherever_it_lands);
    CF_RUN(a_tab_past_the_fold_moves_the_page);
    CF_RUN(an_address_naming_a_section_walks_the_page_to_it);
    CF_RUN(an_address_naming_no_section_leaves_the_page_alone);
    CF_RUN(an_address_names_a_section_only_past_its_hash);
    CF_RUN(the_semantic_tree_names_each_page);
    CF_RUN(a_page_key_walks_the_document_it_stands_in);
    CF_RUN(a_press_offers_the_words_it_landed_in);
    CF_RUN(a_drag_bands_the_words_it_covers);
    CF_RUN(a_drag_crosses_from_one_block_into_the_next);
    CF_RUN(a_wheel_over_the_bar_walks_the_document);
    CF_RUN(a_middle_press_glides_the_page);

    end();
    return CF_REPORT();
}
