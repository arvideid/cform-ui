#include <math.h>
#include <stdio.h>
#include <stdlib.h>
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
#include "gallery_page.h"

/*
 * The gallery page drawn through the real frame pipeline against the headless
 * recorder instead of a window: the same chapter builders gallery.c ships,
 * driven across surfaces and scripted interactions, with the command stream
 * checked as data on every submit. The three defects the gallery once hid - a
 * track array on the stack, a missing shrink, a rounded fill cut to a clip -
 * all showed up as geometry the stream carried wrongly, so the checks are on
 * the stream: finite numbers, clips inside the output, radii within their own
 * box, and a sharp fill, which arrives pre-cut, never outside its clip or the
 * viewport. A preserved rounded, image, border or text rect may legitimately
 * cross a clip, so those are judged by the scissor they name, not by their own
 * edges.
 */

#define SCENARIO_ARENA_BYTES (256u * 1024u)
#define SESSION_FRAME_BYTES (1024u * 1024u)

/* What the last frame's submit carried: read by find_* helpers so a case
 * can see what the page paints after each step. */
static const cf_command *recorded;
static uint32_t recorded_count;
static cf_ctx *session;
static bool session_open;
static cf_cursor last_cursor;
/* The frame's other device answer, read where the cursor's is: whether the box holding
 * the keyboard takes written text. */
static bool last_text;
static cf_backend shell_backend;
/* The last rendered viewport, so helpers and stream checks can judge
 * geometry against the same offer the layout was measured in. */
static cf_rect current_viewport;

/* The block the page declares from, the way a driver's own program keeps one. It is a
 * fixture of this tier rather than a global of the page: the cases read the buffers the
 * field edited and the line a handler wrote, which is what a host that owns its page can
 * see, and one block stands for the one window a case is driving. */
static gallery_host host;

/* The fake font the page measures and paints through: a fixed rhythm and a
 * fixed advance, the same table shape a real font backend answers, so every
 * position an assertion derives from text is a number the test knows. */
static cf_text_metrics mono_metrics(void *font) {
    (void)font;
    return (cf_text_metrics){.line_height = 20.0f};
}

static float mono_advance(void *font, uint32_t codepoint, uint32_t previous) {
    (void)font, (void)codepoint, (void)previous;
    return 10.0f;
}

static bool mono_has_glyph(void *font, uint32_t codepoint) {
    (void)font, (void)codepoint;
    return true;
}

static const cf_text_ops mono_ops = {mono_metrics, mono_advance, mono_has_glyph};
/* The inspector's line height asks the font for metrics through its handle,
 * and treats a NULL handle as "no font here". The mono helpers ignore the
 * pointer, so any stable non-null address works; a sentinel static keeps
 * that rule off the code path. */
static int mono_handle_sentinel;
static cf_font mono_font = {.handle = &mono_handle_sentinel, .ops = &mono_ops};

/* The recorder leaves create_texture NULL; the page still needs a non-zero
 * id so an image command reads as an uploaded texture rather than the one
 * nobody filled. A monotonic counter is enough - the stream is judged on
 * the id being non-zero, not on the pixels it names. */
static uint32_t next_texture;

static uint32_t fake_create_texture(void *user_data, uint32_t width, uint32_t height,
                                    const void *pixels) {
    (void)user_data, (void)width, (void)height, (void)pixels;
    return ++next_texture;
}

static bool finite_number(float value) {
    return isfinite(value) != 0;
}

static bool finite_rect(cf_rect rect) {
    return finite_number(rect.x) && finite_number(rect.y) && finite_number(rect.width) &&
           finite_number(rect.height);
}

static bool rects_overlap(cf_rect a, cf_rect b) {
    return a.x < b.x + b.width && b.x < a.x + a.width && a.y < b.y + b.height &&
           b.y < a.y + a.height;
}

/* Whether the point lies in the box, the way the hit test reads it: inside the left and top edge
 * and short of the far ones, so a row that laid no height holds nothing. */
static bool rests_inside(cf_point at, cf_rect box) {
    return at.x >= box.x && at.x < box.x + box.width && at.y >= box.y && at.y < box.y + box.height;
}

static bool rect_inside(cf_rect inner, cf_rect outer) {
    return inner.x >= outer.x - 0.01f && inner.y >= outer.y - 0.01f &&
           inner.x + inner.width <= outer.x + outer.width + 0.01f &&
           inner.y + inner.height <= outer.y + outer.height + 0.01f;
}

#define STREAM_FAIL(...)                                                                           \
    do {                                                                                           \
        printf("    FAIL stream at %.0fx%.0f: ", current_viewport.width, current_viewport.height); \
        printf(__VA_ARGS__);                                                                       \
        printf("\n");                                                                              \
        cf_failures++;                                                                             \
    } while (0)

/* The invariants every submitted frame must hold, judged against the
 * viewport that offer laid the page out in. Paint emits an empty clip
 * (0,0,0,0) as a sentinel meaning "outside any clipping box; the screen
 * bounds itself", so those commands are judged against the viewport. */
static bool clip_is_none(cf_rect clip) {
    return clip.width == 0.0f && clip.height == 0.0f;
}

static void check_stream(const cf_command *commands, uint32_t count, cf_rect viewport) {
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

        /* A named clip must fit inside the viewport; the (0,0,0,0) sentinel
         * says "nothing to scissor" and is not a violation. */
        if (!clip_is_none(command.clip) && !rect_inside(command.clip, viewport)) {
            STREAM_FAIL("command %u kind %d scissors outside the output", i, (int)command.kind);
        }

        /* A clip with extent in one axis but not the other cannot come from
         * a walk - carried_clip returns either the sentinel or a real rect
         * from a box that clips. */
        if ((command.clip.width == 0.0f) != (command.clip.height == 0.0f)) {
            STREAM_FAIL("command %u kind %d clips to a half-empty box", i, (int)command.kind);
        }

        /* Half the shorter side is the most a corner can be round before it
         * is a circle's whole quarter; past it the arc eats its own border. */
        const float shorter =
            command.rect.width < command.rect.height ? command.rect.width : command.rect.height;

        if (command.radius > shorter / 2.0f + 0.01f) {
            STREAM_FAIL("command %u kind %d rounds a %fx%f box by %f", i, (int)command.kind,
                        command.rect.width, command.rect.height, command.radius);
        }

        if (command.kind == CF_COMMAND_FILL && command.radius == 0.0f) {
            /* A sharp fill inside a clip is cut before it is emitted;
             * spilling its own clip means the cut was skipped. A sharp fill
             * outside any clip carries the sentinel and is not cut, so the
             * only judgement left is that its rect still reaches the screen. */
            if (!clip_is_none(command.clip) && !rect_inside(command.rect, command.clip)) {
                STREAM_FAIL("fill %u arrives uncut against its clip", i);
            }

            if (!rect_inside(command.rect, viewport)) {
                STREAM_FAIL("fill %u sits outside the output", i);
            }
        }

        if (command.kind == CF_COMMAND_TEXT && command.text.length == 0u) {
            STREAM_FAIL("text command %u carries no bytes", i);
        }

        if (command.kind == CF_COMMAND_IMAGE && command.texture == 0u) {
            STREAM_FAIL("image command %u names the texture nobody uploaded", i);
        }
    }
}

/* ---------- predicates over the recorded stream, captured via file-scope ---- */

static cf_size current_size(void) {
    return (cf_size){current_viewport.width, current_viewport.height};
}

/* page_box's shape: the fill that spans the current output. */
static bool accept_page_fill(const cf_command *command) {
    return fabsf(command->rect.width - current_viewport.width) < 0.5f &&
           fabsf(command->rect.height - current_viewport.height) < 0.5f;
}

/* The bigger-output case checks the same shape against 1600x1200 rather than
 * whatever surface currently is; a distinct predicate keeps page_box honest. */
static bool accept_bigger_fill(const cf_command *command) {
    return fabsf(command->rect.width - 1600.0f) < 0.5f &&
           fabsf(command->rect.height - 1200.0f) < 0.5f;
}

/* The field-box hunt needs the echo's y to sit above it. */
static float field_echo_y;

/* The memo's caption sits below the box the other mode declared, so the hunt for that box
 * needs the caption's y the same way the entry's hunt needs its echo. */
static float memo_caption_y;

static cf_point memo_press;

/* Where the press that focused the field landed, for the case that moves from there. */
static cf_point field_press;

static bool accept_field_box(const cf_command *command) {
    return command->rect.y + command->rect.height <= field_echo_y + 1.0f &&
           command->rect.width > 100.0f && command->rect.height > FIELD_HEIGHT - 1.0f &&
           command->rect.height < 2.0f * FIELD_HEIGHT;
}

/* ---------- find helpers ---------- */

/* The last command whose text is exactly the needle. A wrapped paragraph
 * arrives as one command per line, so a full sentence is one line and a
 * prefix hunt is not needed for it. */
static cf_rect find_text_rect(const char *needle, bool *found) {
    const cf_string want = cf_string_of(needle);
    cf_rect out = {0};

    *found = false;

    for (uint32_t i = 0u; i < recorded_count; ++i) {
        const cf_command command = recorded[i];

        if (command.kind == CF_COMMAND_TEXT && command.text.length == want.length &&
            command.text.chars != NULL && memcmp(command.text.chars, needle, want.length) == 0) {
            *found = true;
            out = command.rect;
        }
    }

    if (getenv("GALLERY_DEBUG") != NULL) {
        printf("      [find_text_rect '%s' -> found=%s rect=(%.0f,%.0f %.0fx%.0f) total=%u]\n",
               needle, *found ? "yes" : "no", out.x, out.y, out.width, out.height, recorded_count);
    }

    return out;
}

/*
 * The memo is the same widget with the other word said about it: two rows of its own, and a
 * box taller than the entry's. The height window is what separates the two field fills, so a
 * page that gave the memo a different height would report the hunt as a precondition that
 * was not met rather than as a wrong assertion.
 */
static bool accept_memo_box(const cf_command *command) {
    return command->rect.y + command->rect.height <= memo_caption_y + 1.0f &&
           command->rect.width > 100.0f && command->rect.height > 2.0f * FIELD_HEIGHT - 1.0f &&
           command->rect.height < 3.0f * FIELD_HEIGHT;
}

static cf_rect find_fill_rect(bool (*accept)(const cf_command *), bool *found) {
    cf_rect out = {0};

    *found = false;

    for (uint32_t i = 0u; i < recorded_count; ++i) {
        const cf_command command = recorded[i];

        if (command.kind == CF_COMMAND_FILL && accept(&command)) {
            *found = true;
            out = command.rect;
        }
    }

    return out;
}

static cf_rect find_text_prefix(const char *prefix, bool *found) {
    const size_t want = strlen(prefix);
    cf_rect out = {0};

    *found = false;

    for (uint32_t i = 0u; i < recorded_count; ++i) {
        const cf_command command = recorded[i];

        if (command.kind == CF_COMMAND_TEXT && command.text.chars != NULL &&
            command.text.length >= (uint32_t)want &&
            memcmp(command.text.chars, prefix, want) == 0) {
            *found = true;
            out = command.rect;
        }
    }

    return out;
}

/* The box the output itself: the page scroller is the one painted box as
 * wide and as tall as the offer, and it is where a wheel asks for the walk. */
static cf_rect page_box(void) {
    bool found = false;
    const cf_rect page = find_fill_rect(accept_page_fill, &found);

    CF_CHECK(found, "the page itself is a painted box");
    return page;
}

static bool page_shows(const char *needle) {
    bool found = false;
    (void)find_text_rect(needle, &found);
    return found;
}

/* The same hunt for a line the page writes out of its state: the report line
 * changes with what happened, so it is named by what it starts with. */
static bool page_reads(const char *prefix) {
    bool found = false;
    (void)find_text_prefix(prefix, &found);
    return found;
}

/*
 * Whether a pointer can be put on a painted box at all. A row that the scroller
 * clips at its edge is still recorded, so "the page shows it" is not "the page can
 * be clicked there": the centre of a box hanging over the bottom edge lands on
 * nothing, and a tap that fires no handler reads as a dead control.
 */
static bool reaches_pointer(cf_rect rect) {
    return rect.y >= current_viewport.y - 0.5f &&
           rect.y + rect.height <= current_viewport.y + current_viewport.height - 0.5f &&
           rect.x >= current_viewport.x - 0.5f &&
           rect.x + rect.width <= current_viewport.x + current_viewport.width - 0.5f;
}

/* The needle is on the page and within reach of a pointer. */
static bool page_reveals(const char *needle) {
    bool found = false;
    const cf_rect rect = find_text_rect(needle, &found);

    if (found) {
        return reaches_pointer(rect);
    }

    /* A line whose text is written from the page's own state - the field's echo, say -
     * is named by what it always starts with rather than by a string that changes with
     * every keystroke. */
    const cf_rect prefix = find_text_prefix(needle, &found);

    return found && reaches_pointer(prefix);
}

/* ---------- events ---------- */

static cf_event move_to(float x, float y) {
    return (cf_event){.type = CF_EVENT_POINTER_MOVE, .position = {x, y}};
}

static cf_event press_at(float x, float y) {
    return (cf_event){.type = CF_EVENT_POINTER_DOWN, .position = {x, y}, .button = 1u};
}

static cf_event release_at(float x, float y) {
    return (cf_event){.type = CF_EVENT_POINTER_UP, .position = {x, y}, .button = 1u};
}

static cf_event wheel_at(float x, float y, float dy) {
    return (cf_event){.type = CF_EVENT_SCROLL, .position = {x, y}, .wheel = {0.0f, dy}};
}

static cf_event typed_text(const char *chars) {
    cf_event event = {.type = CF_EVENT_TEXT};
    event.text = cf_string_of(chars);
    return event;
}

/* What an input method says it is holding, in the shape the device hands it. An empty run is the
 * method finished with what it had, without choosing anything out of it. */
static cf_event holding(const char *run) {
    cf_event event = {.type = CF_EVENT_COMPOSITION};
    event.text = cf_string_of(run);
    return event;
}

static cf_event key_down(cf_key k) {
    return (cf_event){.type = CF_EVENT_KEY_DOWN, .key = k};
}

/* Tab, forward or with shift held: the two directions one key carries. */
static cf_event tab_key(bool backward) {
    return (cf_event){.type = CF_EVENT_KEY_DOWN,
                      .key = CF_KEY_TAB,
                      .mods = backward ? (uint32_t)CF_MOD_SHIFT : 0u};
}

/* An arrow with shift held, which is how a hand makes a selection. */
static cf_event shift_arrow(cf_key key) {
    return (cf_event){
        .type = CF_EVENT_KEY_DOWN, .key = (uint32_t)key, .mods = (uint32_t)CF_MOD_SHIFT};
}

/* A letter key with the modifiers the desk held down with it. */
static cf_event chord(char letter, uint32_t mods) {
    return (cf_event){.type = CF_EVENT_KEY_DOWN, .key = (uint32_t)letter, .mods = mods};
}

/* A scripted schedule: an array of events, the last one a QUIT so the loop
 * knows to stop after submitting what the last event produced. */

/* One session: the page driven through cf_frame_run against the recorder,
 * with the scripted events handed one at a time. The initial frame paints
 * before any event so cf_input's hit-test has rects to work against; every
 * event then runs a frame, and a frame that asked for another runs one
 * more - the same rule the shell keeps. The ctx lives across the call so
 * state accessors can read what the build wrote. */
/* The last rendered viewport, so flush_frames can run its invariant checks
 * against the same offer the layout was measured in. */

static void record_frame(cf_command_list *list) {
    check_stream(list->commands, list->count, current_viewport);

    /* The recorder keeps only what the last frame submitted: a case that
     * asks whether a chapter is on screen after a wheel means what the
     * eye sees now, not a history of every frame the session drew. The
     * commands array grows once and stays; the bytes the frame before it
     * copied come back at each submit, so a walk of ninety steps reads a
     * whole stream at the last one rather than the tail of it. */
    cf_recorder *recorder = shell_backend.user_data;
    recorder->count = 0u;
    shell_backend.submit(shell_backend.user_data, list->commands, list->count);

    recorded = recorder->commands;
    recorded_count = recorder->count;
}

/* How many frames the last flush built, and whether it stopped on its own or on the safety net.
 * A case about motion claims that an animation ends, and only the count can tell a page that came
 * to rest from a loop that was cut short. */
static uint32_t frames_flushed;
static bool flush_hit_guard;

static void flush_frames(void) {
    const float step = 1.0f / 60.0f;
    cf_size size = {current_viewport.width, current_viewport.height};

    /* cf_app_run's rule: a frame that asked for another gets one. The bound
     * is a safety net - the page never asks forever, but a case that broke
     * the ask-when-moving contract would loop here rather than hang. */
    uint32_t guard = 0u;

    while (cf_frame_requested(session) && guard < 1000u) {
        cf_command_list list = {0};
        cf_frame_run(session, build, &host, size, step, &list);
        record_frame(&list);
        ++guard;
    }

    frames_flushed = guard;
    flush_hit_guard = guard >= 1000u;
}

/* One scripted event: cf_input, then any frames the event asked for.
 * Between DOWN and UP the button's slot id persists (cf_store recycles only
 * when a key leaves the tree), so the release still lands on the press. */
static void step(cf_event event) {
    if (event.type == CF_EVENT_QUIT) {
        return;
    }

    cf_input(session, event);

    /* One frame after every event, so a build that reads the new state
     * rebinds rects before the next cf_input. Without this, a switch that
     * disabled a button would leave it still enabled to the very last
     * event of the batch. */
    cf_command_list list = {0};
    cf_frame_run(session, build, &host, (cf_size){current_viewport.width, current_viewport.height},
                 1.0f / 60.0f, &list);
    record_frame(&list);
    flush_frames();
}

/* One frame with no event in it, at a stated interval: what a shell does when the deadline a page
 * left behind runs out. The caret's half arrives this way - nothing the hand did, only time. */
static void run_frame(float seconds) {
    cf_command_list list = {0};
    cf_frame_run(session, build, &host, current_size(), seconds, &list);
    record_frame(&list);
    flush_frames();
}

/* Open a session: a fresh ctx with the theme, fonts and assets a shell
 * installs before the first frame, then one paint that gives hit-testing
 * its rects. The caller then steers with step() and closes with end_session. */
static void start_session(cf_size size) {
    static cf_arena store;
    static cf_recorder recorder;

    if (session_open) {
        cf_ctx_free(session);
        session = NULL;
        session_open = false;
        cf_arena_free(&store);
    }

    if (!cf_arena_init(&store, SCENARIO_ARENA_BYTES)) {
        CF_CHECK(false, "the recorder's store starts");
        return;
    }

    session = cf_ctx_new((cf_ctx_config){.frame_bytes = SESSION_FRAME_BYTES});

    if (session == NULL) {
        CF_CHECK(false, "the session's context starts");
        cf_arena_free(&store);
        return;
    }

    cf_use_theme(session, cf_theme_default());
    recorder.arena = &store;
    recorder.count = 0u;
    recorder.capacity = 0u;
    recorder.commands = NULL;

    shell_backend = cf_backend_recorder(&recorder);
    shell_backend.create_texture = fake_create_texture;

    host.theme = cf_theme_default();
    /* The fixture, not the previous case, decides where a preference starts: a chapter lets a press
     * set one in the context, and a case that runs after it has to see the same page. */
    cf_set_reduce_motion(session, false);
    gallery_host_open(&host, mono_font, mono_font);
    host.logo = (cf_image_content){
        .texture = shell_backend.create_texture(shell_backend.user_data, 8u, 8u, host.checker),
        .width = 32.0f,
        .height = 32.0f};

    current_viewport = (cf_rect){0.0f, 0.0f, size.width, size.height};

    cf_command_list list = {0};
    cf_frame_run(session, build, &host, size, 1.0f / 60.0f, &list);
    record_frame(&list);
    session_open = true;
}

static void end_session(void) {
    last_cursor = cf_frame_cursor(session);
    last_text = cf_frame_takes_text(session);

    if (getenv("GALLERY_DEBUG") != NULL) {
        cf_recorder *r = shell_backend.user_data;
        printf("      [session end: %u commands]\n", r->count);
    }

    CF_CHECK(recorded_count > 0u, "the session submitted a frame");
}

/* The one-shot form a scripted schedule uses: open, feed every event, close.
 * Cases that need to inspect what the page shows between events call the
 * helpers directly instead. */
static void run_session(cf_size size, const cf_event *events, uint32_t count) {
    start_session(size);

    for (uint32_t i = 0u; i < count; ++i) {
        if (events[i].type == CF_EVENT_QUIT) {
            break;
        }

        step(events[i]);
    }

    end_session();
}

static void end_sessions(void) {
    if (session_open) {
        cf_ctx_free(session);
        session = NULL;
        session_open = false;
    }

    /* store is a static inside run_session; the process is exiting and the
     * OS will reclaim. A long-lived host would want the arena freed too. */
}

/* The TAP macro: the label sits inside the button's rect, so pressing at
 * its centre is guaranteed to hit the label, climb to the button via
 * interactive_of and land on release inside the button's rect - the same
 * shape the widget_button tests drive. `at` must be a uint32_t lvalue. */
#define TAP(events, at, name)                                                                      \
    do {                                                                                           \
        bool tap_found_ = false;                                                                   \
        const cf_rect label_ = find_text_rect((name), &tap_found_);                                \
        if (!tap_found_) {                                                                         \
            printf("    FAIL %s:%d: the page does not show '%s'\n", __FILE__, __LINE__, (name));   \
            cf_failures++;                                                                         \
        }                                                                                          \
        if (tap_found_) {                                                                          \
            const float tap_x_ = label_.x + label_.width / 2.0f;                                   \
            const float tap_y_ = label_.y + label_.height / 2.0f;                                  \
            (events)[(*at)++] = press_at(tap_x_, tap_y_);                                          \
            (events)[(*at)++] = release_at(tap_x_, tap_y_);                                        \
        }                                                                                          \
    } while (0)

/* A test that walks to a chapter and then taps needs to keep the session
 * open across the walk; the reveal_to helper does that, and the tap helper
 * runs DOWN + a frame + UP inside it. */

/* The TAP helper: the label sits inside the button's rect, so pressing at
 * its centre is guaranteed to hit the label, climb to the button via
 * interactive_of and land on release inside the button's rect - the same
 * shape the widget_button tests drive. DOWN and UP are two steps with a
 * frame in between, which is what a click looks like to a running shell. */
static bool tap(const char *name) {
    bool found = false;
    const cf_rect label = find_text_rect(name, &found);

    if (!found) {
        printf("    FAIL %s:%d: the page does not show '%s'\n", __FILE__, __LINE__, name);
        cf_failures++;
        return false;
    }

    if (!reaches_pointer(label)) {
        printf("    FAIL %s:%d: '%s' is painted past the edge a pointer can reach\n", __FILE__,
               __LINE__, name);
        cf_failures++;
        return false;
    }

    const float x = label.x + label.width / 2.0f;
    const float y = label.y + label.height / 2.0f;

    step(press_at(x, y));
    step(release_at(x, y));
    return true;
}

/* Walk the current session's page scroll by 192 pixels at a time until the
 * needle is somewhere a pointer can be put on it. The wheel handler would chain
 * to a chapter's own scroller and land wherever it stops, so the helper writes
 * the offset directly and lets the build read it back - the same value a wheel
 * would produce, just without the intermediate hit walk. The session stays open
 * at whichever step reached the needle, so the caller can tap it next. */
#define REVEAL_STEP_PX 192.0f
/* Enough steps to reach the last chapter a page of twenty-three prose rules runs to, counted in the
 * tallest of the design systems the page can be built in: the walk stopped one step short of the
 * chapter at the end twice, once when a chapter was added and once when the louder table - which
 * states bigger marks and roomier pads than the scale it is checked against - grew the document
 * past the old cap. The walk stops at the needle, so a cap larger than the document costs nothing;
 * one smaller than it turns a chapter at the end into a case that reports its precondition instead
 * of its claim. */
#define REVEAL_MAX_STEPS 96u

/* Move the page to a stated offset and repaint. Offsets past the document's
 * height clamp back to its end: the helper does not know the content height, so
 * it states the number and lets the next build put it through the scroller's own
 * inset. */
static bool page_scroll_to(float offset) {
    cf_scroll *held = cf_scroll_of(session, cf_ctx_key(session, "page"));

    if (held == NULL) {
        printf("    FAIL %s:%d: the page has no scroller to walk\n", __FILE__, __LINE__);
        cf_failures++;
        return false;
    }

    held->offset = offset;

    cf_command_list list = {0};
    cf_frame_run(session, build, &host, current_size(), 1.0f / 60.0f, &list);
    record_frame(&list);
    return true;
}

static bool reveal_to(const char *needle, uint32_t max_steps) {
    if (max_steps > REVEAL_MAX_STEPS) {
        max_steps = REVEAL_MAX_STEPS;
    }

    /* Reveal drives whichever session is open; a case that starts from
     * cold gets a fresh one at the default size. */
    if (!session_open) {
        start_session((cf_size){WINDOW_WIDTH, WINDOW_HEIGHT});
    }

    /* If the needle is already reachable, no walking needed. */
    if (page_reveals(needle)) {
        return true;
    }

    for (uint32_t n = 1u; n <= max_steps; ++n) {
        if (!page_scroll_to((float)n * REVEAL_STEP_PX)) {
            return false;
        }

        if (page_reveals(needle)) {
            return true;
        }
    }

    printf("    FAIL %s:%d: no step reaches '%s'\n", __FILE__, __LINE__, needle);
    cf_failures++;
    return false;
}

/* A session that opens at the current size, runs the reveal walk, and hands
 * the caller an open ctx to tap in. run_session remains the standalone form
 * a schedule can drive without an intermediate inspection. */

/* ---------- cases ---------- */

static void the_page_fills_the_recorder(void) {
    const cf_event hands[] = {
        (cf_event){.type = CF_EVENT_QUIT},
    };
    run_session((cf_size){WINDOW_WIDTH, WINDOW_HEIGHT}, hands, 1u);

    /* Chapter 1 alone is a full page's worth: header, prose, three buttons,
     * the switch, the status line, and every card around them. */
    CF_CHECK(recorded_count > 20u, "chapter one paints a full frame's worth");

    bool found = false;
    (void)find_text_rect("cform gallery", &found);
    CF_CHECK(found, "the header's own words arrive");

    (void)find_text_rect("count", &found);
    CF_CHECK(found, "the counter's button reads back");
}

static void a_click_counts_and_a_clear_ends_the_count(void) {
    cf_event hands[8];
    uint32_t at = 0u;

    TAP(hands, &at, "count");
    TAP(hands, &at, "count");
    TAP(hands, &at, "count");
    hands[at++] = (cf_event){.type = CF_EVENT_QUIT};

    run_session(current_size(), hands, at);
    if (getenv("GALLERY_DEBUG") != NULL) {
        uint32_t *c = click_count(session);
        printf("      [clicks ptr=%p value=%u]\n", (void *)c, c != NULL ? *c : 0u);
    }
    CF_CHECK(*click_count(session) == 3u, "three clicks, three counted");

    at = 0u;
    TAP(hands, &at, "clear");
    hands[at++] = (cf_event){.type = CF_EVENT_QUIT};

    run_session(current_size(), hands, at);
    CF_CHECK(*click_count(session) == 0u, "the clear empties the block the name keys");
}

static void a_switched_off_button_takes_no_click(void) {
    cf_event hands[6];
    uint32_t at = 0u;

    TAP(hands, &at, "switch off");
    TAP(hands, &at, "count");
    hands[at++] = (cf_event){.type = CF_EVENT_QUIT};

    run_session(current_size(), hands, at);

    CF_CHECK(*switch_off(session), "the switch flipped");
    CF_CHECK(*click_count(session) == 0u, "the button it disabled fired nothing");
}

/* An arrow with the modifier that turns it into a word key. */
static cf_event word_arrow(cf_key key, uint32_t extra) {
    return (cf_event){
        .type = CF_EVENT_KEY_DOWN, .key = (uint32_t)key, .mods = (uint32_t)CF_MOD_CONTROL | extra};
}

/*
 * Chapter two's field, reached and focused. The caption carries the buffer's bytes, so
 * it is hunted by prefix; the field states its height rather than measuring an empty
 * buffer, so its box is the painted one above that line. Every step is its own frame,
 * because the reveal moves what the page shows and the box hunted has to come from the
 * frame the press lands in. False leaves the precondition reported by the caller.
 */
static bool focus_the_field(void) {
    if (!reveal_to("the buffer holds", REVEAL_MAX_STEPS)) {
        CF_CHECK(false, "the field's echo line can be reached on the page");
        return false;
    }

    bool found = false;
    const cf_rect echo = find_text_prefix("the buffer holds", &found);

    CF_CHECK(found, "the field's echo line is on the page");

    if (!found) {
        return false;
    }

    field_echo_y = echo.y;
    const cf_rect field = find_fill_rect(accept_field_box, &found);

    CF_CHECK(found, "the entry box is painted above its own echo");

    if (!found) {
        return false;
    }

    host.typed.length = 0u;
    /* The refusal count is the buffer's own statement about the keys it turned away, so
     * a case that means to read it starts from none. */
    host.typed.refusals = 0u;
    field_press = (cf_point){.x = field.x + 30.0f, .y = field.y + field.height / 2.0f};
    step(press_at(field_press.x, field_press.y));
    step(release_at(field_press.x, field_press.y));

    return true;
}

/*
 * Chapter two's other box, reached and focused, the way focus_the_field reaches the entry:
 * the caption is hunted by prefix, the box above it by shape, and the press that books focus
 * lands in the middle of that box. The buffer is wiped first, because the rows the caption
 * counts are read out of the bytes the page keeps.
 */
static bool focus_the_memo(void) {
    if (!reveal_to("the memo holds", REVEAL_MAX_STEPS)) {
        CF_CHECK(false, "the memo's caption can be reached on the page");
        return false;
    }

    bool found = false;
    const cf_rect caption = find_text_prefix("the memo holds", &found);

    CF_CHECK(found, "the memo's caption is on the page");

    if (!found) {
        return false;
    }

    memo_caption_y = caption.y;
    const cf_rect box = find_fill_rect(accept_memo_box, &found);

    CF_CHECK(found, "the memo box is painted above its own caption");

    if (!found) {
        return false;
    }

    CF_CHECK(box.height > 2.0f * FIELD_HEIGHT - 1.0f,
             "and the box it was painted in is the two rows the build stated");

    host.memo.length = 0u;
    host.memo.refusals = 0u;
    host.memo.caret = 0u;
    host.memo.mark = 0u;
    memo_press = (cf_point){.x = box.x + 30.0f, .y = box.y + box.height / 2.0f};
    step(press_at(memo_press.x, memo_press.y));
    step(release_at(memo_press.x, memo_press.y));

    return true;
}

static void a_focused_field_takes_what_the_keyboard_wrote(void) {
    /* One session for the whole case: the reveal moves what the page shows, so the box
     * hunted and the point pressed have to come from the same scrolled frame. */
    start_session(current_size());

    if (!focus_the_field()) {
        end_session();
        return;
    }

    step(typed_text("hello"));
    step(typed_text(" world"));
    step(key_down(CF_KEY_BACKSPACE));
    step(move_to(field_press.x, field_press.y));

    /* The shell's two answers are read as the session closes, so the close comes first:
     * what the last frame asked for is what the case then checks. */
    end_session();

    CF_CHECK(host.typed.length == 10u, "five plus six minus the deleted character is ten bytes");
    CF_CHECK(memcmp(host.typed_bytes, "hello worl", 10) == 0, "and they are the bytes typed");
    CF_CHECK(last_cursor == CF_CURSOR_TEXT, "and the pointer over the field asks for the I-beam");
    CF_CHECK(last_text, "and the field the press focused asks the device for written text");
}

/*
 * The clipboard the page is handed, scripted: the bytes the field's chords write
 * and read, so the case checks against a desk it owns rather than against whatever
 * the machine running it happens to hold.
 */
typedef struct scripted_board {
    char text[32];
    uint32_t length;
} scripted_board;

static cf_string script_read(void *user_data, char *out, uint32_t capacity) {
    scripted_board *board = user_data;
    cf_string answer = {.chars = NULL, .length = board->length};

    if (out != NULL && capacity > 0u) {
        const uint32_t taken = board->length < capacity ? board->length : capacity;
        memcpy(out, board->text, taken);
        answer = (cf_string){.chars = out, .length = taken};
    }

    return answer;
}

static bool script_write(void *user_data, cf_string utf8) {
    scripted_board *board = user_data;

    if (utf8.chars == NULL || utf8.length > sizeof board->text) {
        return false;
    }

    memcpy(board->text, utf8.chars, utf8.length);
    board->length = utf8.length;

    return true;
}

static void script_holds(scripted_board *board, const char *run) {
    board->length = (uint32_t)strlen(run);
    memcpy(board->text, run, board->length);
}

/*
 * The field in the page answers the three chords through the clipboard its host
 * named: the wiring the SDL shell runs on, checked here because a page built with a
 * context that never got the pair would type fine and move nothing.
 */
static void the_gallery_field_trades_bytes_with_the_host_it_names(void) {
    scripted_board board = {0};
    const cf_clipboard clipboard = {
        .read = script_read, .write = script_write, .user_data = &board};

    start_session(current_size());
    cf_use_clipboard(session, &clipboard);

    if (!focus_the_field()) {
        end_session();
        return;
    }

    step(typed_text("hello"));
    step(shift_arrow(CF_KEY_LEFT));
    step(shift_arrow(CF_KEY_LEFT));
    step(chord('c', (uint32_t)CF_MOD_CONTROL));

    CF_CHECK(board.length == 2u && board.text[0] == 'l' && board.text[1] == 'o',
             "the chord puts the field's selection on the desk the page was given");
    CF_CHECK(host.typed.length == 5u, "and copy takes no byte out of the buffer");

    step(chord('x', (uint32_t)CF_MOD_CONTROL));

    CF_CHECK(host.typed.length == 3u, "cut drops the bytes the host agreed to hold");

    script_holds(&board, " world");
    step(chord('v', (uint32_t)CF_MOD_CONTROL));

    CF_CHECK(host.typed.length == 9u && memcmp(host.typed_bytes, "hel world", 9) == 0,
             "and paste writes what the host holds over what the field had");

    end_session();
}

/*
 * The same field walked back. Every step is its own frame, so this is the case that
 * says the history rides the keyed block rather than the arena a frame ends in: a page
 * that rebuilt the field and lost the ring would type fine and undo nothing.
 */
static void the_gallery_field_walks_its_own_typing_back(void) {
    start_session(current_size());

    if (!focus_the_field()) {
        end_session();
        return;
    }

    step(typed_text("hello"));
    step(typed_text(" world"));

    CF_CHECK(host.typed.length == 11u, "the page holds what the two runs typed");

    step(chord('z', (uint32_t)CF_MOD_CONTROL));

    CF_CHECK(host.typed.length == 5u && memcmp(host.typed_bytes, "hello", 5) == 0,
             "a chord in a later frame walks the earlier run back out");

    step(chord('z', (uint32_t)CF_MOD_CONTROL));

    CF_CHECK(host.typed.length == 0u, "and one more reaches where the typing started");

    step(chord('y', (uint32_t)CF_MOD_CONTROL));

    CF_CHECK(host.typed.length == 5u,
             "and the key beside it comes forward to where the walk stood");

    end_session();
}

/*
 * The word keys and select-all over the page's own build. `widget_field` checks the same
 * rules against a context it assembles; this is the case that says the chords reach the
 * field through the frame run, since a page that lost the handler would still type and
 * still undo nothing through a path no key takes.
 */
static void the_gallery_field_steps_a_word_and_holds_the_value(void) {
    start_session(current_size());

    if (!focus_the_field()) {
        end_session();
        return;
    }

    step(typed_text("let me in"));
    step(key_down(CF_KEY_HOME));

    CF_CHECK(host.typed.caret == 0u && host.typed.mark == 0u,
             "the caret starts at the front of the value");

    step(word_arrow(CF_KEY_RIGHT, 0u));

    CF_CHECK(host.typed.caret == 3u && host.typed.mark == 3u,
             "one word key spends the word it stands in");

    step(word_arrow(CF_KEY_RIGHT, (uint32_t)CF_MOD_SHIFT));

    CF_CHECK(host.typed.caret == 6u && host.typed.mark == 3u,
             "with shift it crosses the blank and selects the run beyond it");

    step(chord('a', (uint32_t)CF_MOD_CONTROL));

    CF_CHECK(host.typed.caret == 9u && host.typed.mark == 0u,
             "and the chord holds the whole value");

    step(typed_text("x"));

    CF_CHECK(host.typed.length == 1u && host.typed_bytes[0] == 'x',
             "so the next run typed goes over all of it");

    end_session();
}

/*
 * The same field handed one character the reader sees and the bytes of five scalars. This
 * is the case that says the page's field steps and deletes whole clusters through the frame
 * run, and not only the context widget_field assembles for itself.
 */
static void the_gallery_field_edits_a_joined_picture_as_one_character(void) {
    static const char joined[] = "\xF0\x9F\x91\xA8"
                                 "\xE2\x80\x8D"
                                 "\xF0\x9F\x91\xA9"
                                 "\xE2\x80\x8D"
                                 "\xF0\x9F\x91\xA7";

    start_session(current_size());

    if (!focus_the_field()) {
        end_session();
        return;
    }

    step(typed_text(joined));

    CF_CHECK(host.typed.length == 18u, "the family lands whole: eighteen bytes, one character");

    step(typed_text("z"));
    step(key_down(CF_KEY_BACKSPACE));

    CF_CHECK(host.typed.length == 18u, "the letter beside it goes on its own key");

    step(key_down(CF_KEY_BACKSPACE));

    CF_CHECK(host.typed.length == 0u, "and one more takes the joined pictures whole");

    step(typed_text(joined));
    step(shift_arrow(CF_KEY_LEFT));

    CF_CHECK(host.typed.caret == 0u && host.typed.mark == 18u,
             "shift+left holds the whole character, not the byte it ends on");

    step(typed_text("Q"));

    CF_CHECK(host.typed.length == 1u && host.typed_bytes[0] == 'Q',
             "and what is written replaces it");

    end_session();
}

/*
 * Whether the page is ruling the run it says it is holding. The box comes off the frame rather
 * than out of a guess, so this is the check that says the paint and the geometry agree: the rule
 * the walk lays and the rect the shell would hand a candidate window are the same numbers, and a
 * change to one that left the other behind would fail here rather than on someone's desktop.
 */
static cf_rect wanted_rule;

static bool accept_marked_rule(const cf_command *command) {
    return fabsf(command->rect.x - wanted_rule.x) < 0.5f &&
           fabsf(command->rect.y - wanted_rule.y) < 0.5f &&
           fabsf(command->rect.width - wanted_rule.width) < 0.5f &&
           fabsf(command->rect.height - wanted_rule.height) < 0.5f;
}

static bool the_run_is_ruled(void) {
    const cf_rect box = cf_frame_composition_rect(session);

    if (box.width <= 0.0f || box.height <= 0.0f) {
        return false;
    }

    /* One point along the row's bottom edge, the width the run took. */
    wanted_rule = (cf_rect){box.x, box.y + box.height - 1.0f, box.width, 1.0f};

    bool found = false;
    (void)find_fill_rect(accept_marked_rule, &found);
    return found;
}

static bool holds_the_bytes(const cf_command *command, const char *bytes, size_t want) {
    if (command->text.chars == NULL || command->text.length < (uint32_t)want) {
        return false;
    }

    for (uint32_t at = 0u; at + (uint32_t)want <= command->text.length; ++at) {
        if (memcmp(command->text.chars + at, bytes, want) == 0) {
            return true;
        }
    }

    return false;
}

/*
 * Whether the entry box itself paints the bytes in a line it lays. The hunt has to stay inside the
 * box to mean anything - the page's own prose carries the letters of any short run, and a hunt over
 * the whole stream would answer for a sentence nobody was deciding. The row's text is also the only
 * place a run can be seen once the keyboard has moved: the composition rect reads empty either
 * way, because the claim gates the answer rather than the bytes. A box that went on underlining
 * letters nobody can commit any more is a ghost the reader watches vanish under their own fingers.
 */
static bool the_entry_paints(const char *bytes) {
    bool boxed = false;
    const cf_rect box = find_fill_rect(accept_field_box, &boxed);
    const size_t want = strlen(bytes);

    if (!boxed) {
        return false;
    }

    for (uint32_t i = 0u; i < recorded_count; ++i) {
        const cf_command command = recorded[i];

        if (command.kind == CF_COMMAND_TEXT && rect_inside(command.rect, box) &&
            holds_the_bytes(&command, bytes, want)) {
            return true;
        }
    }

    return false;
}

/*
 * Chapter two's memo, hunted in the frame the page is standing on rather than in the one an earlier
 * reveal left behind: the press that moves the keyboard has to land inside a box the reader can
 * actually see. False says the chapter is not in the fold, which the caller reports.
 */
static bool memo_box_in_view(cf_rect *out) {
    bool found = false;
    const cf_rect caption = find_text_prefix("the memo holds", &found);

    if (!found) {
        return false;
    }

    memo_caption_y = caption.y;
    const cf_rect box = find_fill_rect(accept_memo_box, &found);

    if (!found || !reaches_pointer(box)) {
        return false;
    }

    *out = box;
    return true;
}

/*
 * Chapter two's entry, hunted in the frame the page is standing on. The echo is re-read first
 * because the box is found relative to it, and a walk that moved the page leaves the old number
 * pointing at whatever row happens to sit there now.
 */
static bool entry_box_in_view(cf_rect *out) {
    bool found = false;
    const cf_rect echo = find_text_prefix("the buffer holds", &found);

    if (!found) {
        return false;
    }

    field_echo_y = echo.y;
    const cf_rect box = find_fill_rect(accept_field_box, &found);

    if (!found || !reaches_pointer(box)) {
        return false;
    }

    *out = box;
    return true;
}

/*
 * The protocol an input method walks, replayed over the page the window shows: the method says
 * what it is holding, the page underlines it without taking it for the value, the keystroke that
 * built it never arrives twice, the chosen character lands where the run stood, and a run given up
 * leaves no bytes and no rule behind. Every step is its own frame, so this is also the case that
 * says the preedit rides the keyed block across builds rather than the arena a frame ends in.
 */
static void the_gallery_field_decides_a_run_the_method_hands_it(void) {
    start_session(current_size());

    if (!focus_the_field()) {
        end_session();
        return;
    }

    CF_CHECK(cf_frame_composition_rect(session).width == 0.0f,
             "the page opens with nothing being decided");

    step(holding("ni"));

    CF_CHECK(host.typed.length == 0u && host.typed.refusals == 0u,
             "a run still being weighed is not the value the page reads back");
    CF_CHECK(page_reads("the buffer holds 0 bytes (0 refused)"),
             "and the echo line says so beside letters it does not hold");

    const cf_rect held = cf_frame_composition_rect(session);
    CF_CHECK(held.width == 20.0f && held.height == 20.0f,
             "the two bytes sit across one row the page's own font lays");
    CF_CHECK(the_run_is_ruled(), "and they are underlined where the page says they stand");
    CF_CHECK(the_entry_paints("ni"), "and the letters themselves reach the line the box paints");

    /* A notch of the wheel under a run the method has not finished is the case a candidate window
     * feels most: the page carries the entry away while the letters are still being chosen. The
     * answer is read against the rect the frame laid under the box, so it rides the page, and
     * comparing it with the rule the same frame paints is what catches an answer that stayed over
     * the row the keystroke came in on. */
    const float stood_on = held.y;

    /* One notch, which the scroller walks as ninety-six points of the document. */
    step(wheel_at(held.x + held.width / 2.0f, held.y + held.height / 2.0f, 1.0f));

    const cf_rect ridden = cf_frame_composition_rect(session);

    CF_CHECK(ridden.width == 20.0f && ridden.height == 20.0f,
             "the notch takes nothing away from the run still being weighed");
    CF_CHECK(ridden.y == stood_on - 96.0f,
             "and a page that moved under the run moved the box the candidates stand beside");
    CF_CHECK(the_run_is_ruled(),
             "the rule the paint lays and the box a platform is told are still the same numbers");
    CF_CHECK(host.typed.length == 0u, "and none of it reached the value");

    step(holding("nihao"));

    CF_CHECK(cf_frame_composition_rect(session).width == 50.0f,
             "the next run the method states replaces the one it held");

    step(typed_text("\xE6\x9D\x8E"));

    CF_CHECK(host.typed.length == 3u && memcmp(host.typed_bytes, "\xE6\x9D\x8E", 3) == 0,
             "the character chosen out of it goes in where the run stood");
    CF_CHECK(cf_frame_composition_rect(session).width == 0.0f,
             "and the run it was decided from is gone");
    CF_CHECK(!the_run_is_ruled(), "with nothing left to underline");
    CF_CHECK(page_reads("changes the page heard: 1"), "and the commit is the one change it heard");

    /* A desk hands the keys and the preedit for the same physical press. Asked against a buffer
     * that holds a byte, the ask is the sharp one: a key that got through would take the committed
     * character back out, which is the letter nobody typed. */
    step(holding("si"));
    step(key_down(CF_KEY_BACKSPACE));

    CF_CHECK(host.typed.length == 3u && memcmp(host.typed_bytes, "\xE6\x9D\x8E", 3) == 0,
             "a key the method already spent takes no byte the value holds");

    step(holding(""));

    CF_CHECK(host.typed.length == 3u && memcmp(host.typed_bytes, "\xE6\x9D\x8E", 3) == 0,
             "a run given up takes its bytes back and adds none");
    CF_CHECK(cf_frame_composition_rect(session).width == 0.0f,
             "and the box it stood in goes empty the same frame");
    CF_CHECK(!the_entry_paints("si"), "and the given-up letters stop being painted with it");
    CF_CHECK(page_reads("changes the page heard: 1"),
             "and giving up on a run is no change to the value at all");

    step(holding("san"));
    step(tab_key(false));

    CF_CHECK(cf_frame_composition_rect(session).width == 0.0f,
             "Tab walks the ring and takes the run with it");
    CF_CHECK(host.typed.length == 3u,
             "and a run nobody committed never reached the buffer behind it");
    CF_CHECK(the_entry_paints("\xE6\x9D\x8E"),
             "and the box the keyboard left goes on painting what it is actually holding");
    CF_CHECK(!the_entry_paints("san"), "nor is the run left standing on it");

    /* The other way the keyboard leaves a box, and the one the field cannot serve for itself: a
     * hand that presses somewhere else. Tab reaches the field holding the run, which ends it in its
     * own handler; a press onto the memo reaches it as nothing at all, so only the frame's reading
     * of the claim can take the run back. The memo is a field too, which is what makes the answer
     * worth reading - with the keyboard still standing on a box that takes text, an empty box can
     * only mean the claim went back with the keyboard.
     *
     * The walk asks for the memo's caption first and reads both boxes out of the frame that answer
     * produced. A press at a stale point lands on whatever row the scroll left there: this case
     * once handed its run to the memo that way and still read the width it wanted, because the
     * width says nothing about which box claimed it. */
    if (!reveal_to("the memo holds", REVEAL_MAX_STEPS)) {
        CF_CHECK(false, "the memo caption can be reached in the frame the run stands in");
        end_session();
        return;
    }

    cf_rect entry_box;
    cf_rect memo_box;

    if (!entry_box_in_view(&entry_box)) {
        CF_CHECK(false, "the entry box is reachable in the same frame as the memo");
        end_session();
        return;
    }

    if (!memo_box_in_view(&memo_box)) {
        CF_CHECK(false, "and the memo box is under a pointer there too");
        end_session();
        return;
    }

    step(press_at(entry_box.x + 30.0f, entry_box.y + entry_box.height / 2.0f));
    step(release_at(entry_box.x + 30.0f, entry_box.y + entry_box.height / 2.0f));
    step(holding("si"));

    const cf_rect claimed = cf_frame_composition_rect(session);

    CF_CHECK(claimed.width == 20.0f && claimed.y >= entry_box.y &&
                 claimed.y < entry_box.y + entry_box.height,
             "the entry is deciding a run again, on its own row under its own keyboard");
    CF_CHECK(the_entry_paints("si"), "and the run reaches the line the entry paints");

    step(press_at(memo_box.x + 30.0f, memo_box.y + memo_box.height / 2.0f));
    step(release_at(memo_box.x + 30.0f, memo_box.y + memo_box.height / 2.0f));

    CF_CHECK(cf_frame_takes_text(session), "and the keyboard is still on a box that takes text");
    CF_CHECK(cf_frame_composition_rect(session).width == 0.0f,
             "yet the run is gone the frame the hand moved off its box");
    CF_CHECK(!the_entry_paints("si"),
             "and the box it was typed into stops painting letters nobody can commit any more");
    CF_CHECK(the_entry_paints("\xE6\x9D\x8E"),
             "while that box goes on painting the character it was given");
    CF_CHECK(page_reads("the memo holds 0 bytes"),
             "and the box the keyboard moved to took no byte of a run it never decided");
    CF_CHECK(host.typed.length == 3u && memcmp(host.typed_bytes, "\xE6\x9D\x8E", 3) == 0,
             "what the person settled on stays, whoever the keyboard went to next");

    end_session();
}

/* Where chapter fifteen's caption was painted, so the box hunted above it is the one on that card
 * rather than a field on some chapter the page has not scrolled past yet. */
static float composed_caption_y;

static bool accept_composed_box(const cf_command *command) {
    return command->rect.y + command->rect.height <= composed_caption_y + 1.0f &&
           command->rect.width > 100.0f && command->rect.height > FIELD_HEIGHT - 1.0f &&
           command->rect.height < 2.0f * FIELD_HEIGHT;
}

/* The strip chapter fifteen stands under a run, last read from the frame the page is on. */
static cf_rect wanted_strip;

static bool accept_composed_strip(const cf_command *command) {
    return fabsf(command->rect.x - wanted_strip.x) < 0.5f &&
           fabsf(command->rect.y - wanted_strip.y) < 0.5f &&
           fabsf(command->rect.width - wanted_strip.width) < 0.5f &&
           fabsf(command->rect.height - wanted_strip.height) < 0.5f;
}

/* Whether the strip is painted where the frame says it belongs, whoever the frame now says anything
 * to: once a run is given up the answer is empty, so the hunt that says the strip went with it has
 * to read against the numbers the strip stood on rather than against a rect that no longer arrives.
 */
static bool a_strip_stands(void) {
    bool found = false;
    (void)find_fill_rect(accept_composed_strip, &found);
    return found;
}

static bool the_strip_stands_under_the_run(void) {
    const cf_rect told = cf_frame_composition_rect(session);

    if (told.width <= 0.0f || told.height <= 0.0f) {
        return false;
    }

    wanted_strip = (cf_rect){told.x, told.y + told.height, told.width, CANDIDATE_BAND};
    return a_strip_stands();
}

/*
 * The agreement a candidate window lives on, checked against the page a person looks at: the box
 * the shell is handed and the place the page stands its own list are the same numbers. The chapter
 * lays its strip from the run's offsets inside its box, which is all a build can read before the
 * frame has laid anything, and the shell is handed those offsets plus the rect this frame put under
 * them. A notch of the wheel between the two readings is what says the strip was laid against the
 * frame rather than remembered from the keystroke that started the run.
 */
static void the_gallery_page_lays_its_strip_where_the_shell_is_told(void) {
    start_session(current_size());

    if (!reveal_to("no run is standing in this box", REVEAL_MAX_STEPS)) {
        CF_CHECK(false, "chapter fifteen's box can be reached on the page");
        end_session();
        return;
    }

    bool found = false;
    const cf_rect caption = find_text_prefix("no run is standing in this box", &found);

    if (!found) {
        CF_CHECK(false, "and its caption is painted on the frame the reveal stopped on");
        end_session();
        return;
    }

    composed_caption_y = caption.y;
    const cf_rect box = find_fill_rect(accept_composed_box, &found);

    if (!found || !reaches_pointer(box)) {
        CF_CHECK(false, "the box to compose in is painted above its own caption, under a pointer");
        end_session();
        return;
    }

    host.composed.length = 0u;
    host.composed.refusals = 0u;
    host.composed.caret = 0u;
    host.composed.mark = 0u;

    step(press_at(box.x + 30.0f, box.y + box.height / 2.0f));
    step(release_at(box.x + 30.0f, box.y + box.height / 2.0f));

    CF_CHECK(
        cf_frame_composition_rect(session).width == 0.0f,
        "a box the keyboard has just been handed answers no run, so the page has nothing to lay");

    step(holding("ni"));

    const cf_rect told = cf_frame_composition_rect(session);

    CF_CHECK(told.width == 20.0f && told.height == 20.0f,
             "the run the box is deciding measures the bytes it was handed, on a row of its own");
    CF_CHECK(the_run_is_ruled(), "and the page rules those bytes from under");
    CF_CHECK(the_strip_stands_under_the_run(),
             "the strip the page lays stands on the box a platform is told to put its list beside");

    /*
     * Half a notch the other way, which the scroller walks as forty-eight logical points of the
     * document. What this case is about is a page that moved between two readings, not how far a
     * whole detent goes: asked for the full ninety-six, the box rides out of the viewport and the
     * strip under it stops being painted for a reason that has nothing to do with the agreement
     * being checked. The whole distance a notch walks is pinned in the scroller's own unit case.
     */
    step(wheel_at(box.x + 30.0f, box.y + box.height / 2.0f, -0.5f));

    const cf_rect moved = cf_frame_composition_rect(session);

    CF_CHECK(moved.width == 20.0f && moved.height == 20.0f,
             "the notch takes nothing away from the run still being weighed");
    CF_CHECK(moved.y == told.y + 48.0f,
             "and a page that moved under a run the method has not finished moves the box with it");
    CF_CHECK(the_strip_stands_under_the_run(),
             "so the strip the page paints and the box the shell is told are still one number");
    CF_CHECK(host.composed.length == 0u, "and none of it reached the value while the page moved");

    step(holding(""));

    CF_CHECK(cf_frame_composition_rect(session).width == 0.0f,
             "a run given up answers no box, which is where a platform puts its list away");
    CF_CHECK(!a_strip_stands(),
             "and the strip the page stood is gone along with the rule under it");
    CF_CHECK(!the_run_is_ruled(), "nothing is ruled under any more");
    CF_CHECK(page_reads("no run is standing in this box"),
             "the line under the box says what it said before the method started");
    CF_CHECK(host.composed.length == 0u, "and giving up leaves no bytes behind in the value");

    end_session();
}

/*
 * The page's field over a sixty-four byte buffer: the run that would not fit whole
 * lands nowhere and is counted, which is the difference the reader sees between a field
 * that is full and a field that stopped answering.
 */
static void the_gallery_field_says_what_it_had_no_room_for(void) {
    static const char wide[] = "abcdefghijklmnopqrstuvwxyz0123456789ABCDE";
    static const char short_run[] = "twenty-five bytes here!!!";

    start_session(current_size());

    if (!focus_the_field()) {
        end_session();
        return;
    }

    step(typed_text(wide));

    CF_CHECK(host.typed.length == 41u && host.typed.refusals == 0u,
             "the first run fits the page's buffer");

    step(typed_text(wide));

    CF_CHECK(host.typed.length == 41u && host.typed.refusals == 1u,
             "the one that would overflow it lands nowhere and is said");

    step(chord('a', (uint32_t)CF_MOD_CONTROL));
    step(typed_text(short_run));

    CF_CHECK(host.typed.length == 25u && host.typed.refusals == 1u,
             "and a run the selection freed is no refusal at all");

    end_session();
}

/*
 * The two asks chapter two's field can be handed and answers the other way round: the
 * space bar is the character the device sends beside it, so the box keeps it and the
 * page hears nothing, while Enter runs the handler the page put on the field itself.
 */
static void the_gallery_field_saves_on_enter_and_types_a_space(void) {
    start_session(current_size());

    if (!focus_the_field()) {
        end_session();
        return;
    }

    CF_CHECK(page_reads("asked to save: nothing since the page opened"),
             "the page says no value has been asked for");

    step(typed_text("save me"));
    step(key_down(CF_KEY_SPACE));

    CF_CHECK(host.typed.length == 7u, "a key down with no text alongside it writes no byte");
    CF_CHECK(page_reads("asked to save: nothing since the page opened"),
             "and the space a person is typing asks the page to save nothing");

    step(typed_text(" "));

    CF_CHECK(host.typed.length == 8u, "the character itself comes from the device as text");

    step(key_down(CF_KEY_ENTER));

    CF_CHECK(page_reads("asked to save: save me"),
             "Enter hands the whole value to the door the page put on the field");

    end_session();
}

/*
 * The other door chapter two's field reports through. The page counts the keys that moved
 * the bytes it owns and paints the count, so a reader can see the rule the door keeps: a run
 * is one change however many letters it carried, and the keys that move the caret or hold the
 * selection leave the number where it stands.
 */
static void the_gallery_page_hears_the_value_move_and_not_the_caret(void) {
    start_session(current_size());

    if (!focus_the_field()) {
        end_session();
        return;
    }

    CF_CHECK(page_reads("changes the page heard: 0"), "an untouched buffer has moved nowhere");

    step(typed_text("save me"));

    CF_CHECK(host.typed.length == 7u && page_reads("changes the page heard: 1"),
             "one run of bytes is one report, however many it wrote");

    step(key_down(CF_KEY_LEFT));
    step(key_down(CF_KEY_HOME));
    step(chord('a', (uint32_t)CF_MOD_CONTROL));

    CF_CHECK(page_reads("changes the page heard: 1"),
             "a caret that walks and a value that is held are no change to it");

    step(key_down(CF_KEY_BACKSPACE));

    CF_CHECK(host.typed.length == 0u && page_reads("changes the page heard: 2"),
             "the key that took the bytes is the next report");

    end_session();
}

/*
 * The two modes of the same widget, side by side on one page. The memo was declared for rows,
 * so Enter writes one and the page is asked to save nothing, and its arrows walk the caret
 * between the rows the box paints; the entry above it keeps the key as the page's ask and
 * refuses the break altogether. The memo's third row is the other half of the rule: the box
 * stays the two rows the build stated while the value lays three, because the mode is a word
 * the build said and not a reading of what the box turned out to be.
 */
static void the_two_modes_answer_the_same_keys_differently(void) {
    start_session(current_size());

    if (!focus_the_memo()) {
        end_session();
        return;
    }

    step(typed_text("first line"));
    step(key_down(CF_KEY_ENTER));
    step(typed_text("second"));

    CF_CHECK(host.memo.length == 17u && host.memo_chars[10] == '\n',
             "Enter writes the break a memo is declared to hold");
    CF_CHECK(page_reads("the memo holds 17 bytes and 1 break"),
             "and the caption says the break is in the value the page reads");
    CF_CHECK(page_reads("asked to save: nothing since the page opened"),
             "the key that broke a line asks the page to save nothing");

    step(key_down(CF_KEY_UP));

    CF_CHECK(host.memo.caret == 6u, "one arrow steps onto the row above, six characters in");

    step(shift_arrow(CF_KEY_DOWN));

    CF_CHECK(host.memo.caret == 17u && host.memo.mark == 6u,
             "and holding shift reaches down over the row it came back from");

    /* The shift above left a range held, and a key that writes takes what is selected: end
     * the walk at the value's own edge before adding to it. */
    step(key_down(CF_KEY_END));
    step(key_down(CF_KEY_ENTER));
    step(typed_text("third"));

    CF_CHECK(host.memo.length == 23u && page_reads("the memo holds 23 bytes and 2 break"),
             "a third row lands in the value the same way");

    step(key_down(CF_KEY_UP));

    CF_CHECK(host.memo.caret == 16u,
             "and the arrow finds the row above it, which the box slides to show");

    /* The other box on the same page, with the other word said about it. */
    if (!focus_the_field()) {
        end_session();
        return;
    }

    step(typed_text("done memo"));
    step(key_down(CF_KEY_ENTER));

    CF_CHECK(page_reads("asked to save: done memo"),
             "the single-line box hands the same key to the door the page put on it");
    CF_CHECK(host.memo.length == 23u, "and adds no row to the value the other box is keeping");

    end_session();
}

static void the_narrow_button_pins_the_well_and_the_lines_follow(void) {
    /* The chip and the well live in chapter three; a walk puts it on screen. */
    if (!reveal_to("narrow it", 12u)) {
        return;
    }

    tap("narrow it");
    end_session();

    CF_CHECK(*narrow_text(session), "the press flipped the pinch");
}

static void the_wheel_walks_the_page_it_lands_on(void) {
    const cf_event probe[] = {
        (cf_event){.type = CF_EVENT_QUIT},
    };
    run_session(current_size(), probe, 1u);
    const cf_rect page = page_box();

    cf_event hands[4];
    uint32_t at = 0u;

    hands[at++] = wheel_at(page.x + 50.0f, page.y + 50.0f, 100.0f);
    hands[at++] = wheel_at(page.x + 50.0f, page.y + 50.0f, 100.0f);
    hands[at++] = (cf_event){.type = CF_EVENT_QUIT};

    run_session(current_size(), hands, at);

    const cf_scroll *held = cf_scroll_of(session, cf_ctx_key(session, "page"));

    CF_CHECK(held != NULL && held->offset >= 150.0f,
             "two notches walk the document toward its end");
}

static void the_panel_keeps_its_own_wheel_and_reveals_its_rows(void) {
    if (!reveal_to("box 0", 12u)) {
        return;
    }

    /* Wheel inside the pane's own content, so the walk climbs through the
     * row into the panel's wheel handler and stops there: the page that
     * carries it holds its place. Aiming at the pane's title bar would land
     * on the chapter card instead, and the page would take the wheel. */
    bool found = false;
    const cf_rect first = find_text_rect("box 0", &found);

    if (!found) {
        CF_CHECK(false, "the pane's first row is on screen before the wheel");
        end_session();
        return;
    }

    const cf_scroll *page_before = cf_scroll_of(session, cf_ctx_key(session, "page"));
    const float page_offset = page_before != NULL ? page_before->offset : 0.0f;

    /* One wheel unit is ninety-six points; the pane's eight rows of sixty
     * want more than one notch to visibly move. */
    step(wheel_at(first.x + first.width / 2.0f, first.y + first.height / 2.0f, 4.0f));
    end_session();

    const cf_scroll *panel = cf_scroll_of(session, cf_ctx_key(session, "panel"));
    const cf_scroll *page = cf_scroll_of(session, cf_ctx_key(session, "page"));

    CF_CHECK(panel != NULL && panel->offset > 0.0f, "the pane walked its own content");
    CF_CHECK(page != NULL && fabsf(page->offset - page_offset) < 1.0f,
             "and the page it sits on did not move");

    /* After the walk the pane's row 0 has scrolled past its top, so the
     * hunt is a prefix - any row that still paints proves the pane kept
     * drawing content rather than falling off the stream. */
    bool row_shown = false;
    (void)find_text_prefix("box", &row_shown);
    CF_CHECK(row_shown, "the pane still paints a row after its wheel");
}

/* The pane's scrollbar track: the one painted box exactly as wide and as tall as
 * the bar the thumb rides, which is what turns the thumb's own numbers into a
 * point on the page. */
static bool accept_track(const cf_command *command) {
    return fabsf(command->rect.width - PANEL_TRACK) < 0.5f &&
           fabsf(command->rect.height - PANEL_VIEWPORT) < 0.5f;
}

static float pane_offset(void) {
    const cf_scroll *held = panel_scroll(session);

    return held != NULL ? held->offset : -1.0f;
}

/* The bar's track as the stream paints it. */
static bool track_rect(cf_rect *out) {
    bool found = false;
    const cf_rect track = find_fill_rect(accept_track, &found);

    if (found) {
        *out = track;
    }

    return found;
}

/* The thumb as it stands this frame, in the page's coordinates: the bar's own
 * numbers, laid on the track the stream shows. */
static bool thumb_rect(cf_rect *out) {
    cf_rect track;

    if (!track_rect(&track)) {
        return false;
    }

    const cf_rect thumb = cf_scrollbar_thumb(panel_bar(), pane_offset());

    *out = (cf_rect){track.x, track.y + thumb.y, thumb.width, thumb.height};
    return true;
}

/* The point a press has to land on for the thumb to take it. */
static cf_point thumb_grip(cf_rect thumb) {
    return (cf_point){thumb.x + thumb.width / 2.0f, thumb.y + thumb.height / 2.0f};
}

/* Walk the page until the whole bar lies inside the window, and hand back the
 * thumb as that frame paints it. A row being reachable is not enough: the thumb
 * rides below it and slides as the pane moves, and cf_hit_test honours the page's
 * clip, so a press on the part the fold cuts off lands on nothing. */
static bool reveal_thumb(cf_rect *out) {
    for (uint32_t n = 0u; n <= REVEAL_MAX_STEPS; ++n) {
        cf_rect track;

        if (track_rect(&track) && reaches_pointer(track) && thumb_rect(out)) {
            return true;
        }

        if (!page_scroll_to((float)(n + 1u) * REVEAL_STEP_PX)) {
            return false;
        }
    }

    CF_CHECK(false, "no step brings the whole bar inside the window");
    return false;
}

/* The thumb is the one box on the page that keeps a drag of its own between the
 * press and the release, so it is the box a cancellation has to reach: the pane
 * stops following a pointer the window lost, and takes the next one it is given. */
static void a_lost_pointer_ends_the_drag_the_thumb_held(void) {
    /* A session of its own: the pane's offset is state the previous case walked,
     * and a thumb dragged to the bottom of its track is not the one this case
     * presses. */
    start_session((cf_size){WINDOW_WIDTH, WINDOW_HEIGHT});

    /* The walk stops on the bar rather than on a row, so that both drags this case
     * runs press a thumb the window still shows. */
    cf_rect thumb;

    if (!reveal_thumb(&thumb)) {
        end_session();
        return;
    }

    const cf_point grip = thumb_grip(thumb);
    const float start = pane_offset();

    step(press_at(grip.x, grip.y));
    step(move_to(grip.x, grip.y + 40.0f));

    const float dragged = pane_offset();

    CF_CHECK(dragged > start, "the drag walked the pane");

    step((cf_event){.type = CF_EVENT_POINTER_CANCEL, .position = {grip.x, grip.y + 40.0f}});

    /* The pointer travelling back over the thumb is not a hand still holding it.
     * The drag ran from `grip`, so one that had outlived the cancellation would
     * push the pane by the whole distance from that first point rather than by
     * nothing. The thumb slid down with the offset, so its lower edge is one
     * half-height below where the drag left its middle. */
    step(move_to(grip.x, grip.y + 40.0f + thumb.height / 2.0f - 4.0f));

    CF_CHECK(fabsf(pane_offset() - dragged) < 1.0f,
             "a pointer the window lost leaves the pane where it was");

    /* The widget is not wedged by the cancellation: a press that starts after it
     * drags again. The thumb slid with the offset, so it is gripped afresh. */
    if (!thumb_rect(&thumb)) {
        CF_CHECK(false, "the thumb is still painted after the cancellation");
        end_session();
        return;
    }

    const cf_point again = thumb_grip(thumb);

    step(press_at(again.x, again.y));
    step(move_to(again.x, again.y + 40.0f));

    CF_CHECK(pane_offset() > dragged, "and the thumb answers a drag that starts after it");

    /* Letting go ends the second drag the ordinary way, so the session hands on no
     * hold the next case would have to fight. */
    step(release_at(again.x, again.y + 40.0f));

    end_session();
}

static void the_list_builds_only_the_rows_the_viewport_shows(void) {
    /* The list is chapter six, well under the fold at the default height. */
    if (!reveal_to("row 0", 30u)) {
        return;
    }

    /* The list keeps only the rows the viewport can show, so the frame
     * that reveals it declared fewer than half the forty total. */
    CF_CHECK(*rows_built(session) < LIST_ROWS / 2u,
             "the frame declared fewer than half the forty rows");

    bool found = false;
    const cf_rect first = find_text_rect("row 0", &found);

    CF_CHECK(found, "the list's first row reads back");

    if (!found) {
        end_session();
        return;
    }

    const cf_rect viewport = {0.0f, 0.0f, current_viewport.width, current_viewport.height};

    CF_CHECK(rects_overlap(first, viewport), "and it sits where the window can show it");

    /* The page's promise to a pointer is that a row it scrolled into view is reachable: the hit
     * test answers from the frame that laid out, so the box it names carries the point inside the
     * rect that same frame wrote. Which box books the hover is the engine's book, and the node tier
     * holds that claim; the bridge tier reads it back below, off the walk rather than the field. */
    const cf_point rest = {first.x + 5.0f, first.y + first.height / 2.0f};
    step(move_to(rest.x, rest.y));
    end_session();

    const cf_id under = cf_hit_test(session, rest);
    const cf_rect *box = cf_frame_rect(session, cf_node_slot(session, under));

    CF_CHECK(!cf_id_is_none(under), "the point the pointer rests on names a box");
    CF_CHECK(box != NULL && rests_inside(rest, *box),
             "and that box is the one the frame laid under the pointer");
}

static void the_chips_leave_their_number_in_the_state_the_build_reads(void) {
    if (!reveal_to("wrap", 20u)) {
        return;
    }

    tap("wrap");
    end_session();
    CF_CHECK(*picked_rule(session) == RULE_WRAP, "the rule chip wrote its index");

    if (!reveal_to("repeated pair", 30u)) {
        return;
    }

    tap("repeated pair");
    end_session();
    CF_CHECK(*picked_plan(session) == PLAN_REPEAT, "and the plan chip wrote its own");
}

static void the_badge_switch_moves_it_and_the_logo_still_paints(void) {
    if (!reveal_to("put it back in the flow", 30u)) {
        return;
    }

    tap("put it back in the flow");
    end_session();

    CF_CHECK(*badge_in_flow(session), "the badge came back into the flow");
    CF_CHECK(page_shows("v1"), "and the badge paints where the flow put it");
}

static void a_press_sends_the_puck_and_the_page_stops_asking_when_it_lands(void) {
    if (!reveal_to("send it", 40u)) {
        return;
    }

    /* The step helper keeps the session alive so the tween runs to its end
     * inside the frames the press asks for; the flush after the release
     * keeps building while cf_request_frame says the page is mid-motion. */
    tap("send it");
    end_session();

    const cf_tween *tween = slide_tween(session);

    CF_CHECK(tween != NULL && tween->to >= SLIDE_TRAVEL - 0.01f,
             "the press aimed the tween at the far end");
    CF_CHECK(page_shows("bring it back"), "the button now offers the way home");

    /* The name of this case makes two claims the page has to answer to: the trip took the frames
     * more than one to cross, and it ended because it arrived. A flush cut short by the safety net
     * would leave the ask standing, and a page that still owed a frame would keep the shell
     * building a scene that had already settled. */
    CF_CHECK(tween != NULL && tween->elapsed >= tween->duration,
             "the run spent the whole length it was aimed with");
    CF_CHECK(frames_flushed > 1u, "and the puck crossed the lane over more frames than one");
    CF_CHECK(!flush_hit_guard, "the frames stopped coming because the page stopped asking");
    CF_CHECK(!cf_frame_requested(session), "and no frame is owed after the one that landed");
    CF_CHECK(page_shows("360 of 360 points, and the page is at rest"),
             "and the line says which of the two the frame was");
}

/*
 * A reader who asked for less motion gets the destination, not the same trip slowed down. The
 * preference is the context's, since the engine has to read the same word for the mark it turns
 * over, and the build is the only place that can honour it for a tween - the build is what asks for
 * the frame after this one, so the chapter's own switch has to change how many frames a press
 * costs, which is what this case counts. The press that turns the preference back off aims the same
 * tween at the near end, and the trip is long again.
 */
static void asking_for_less_motion_lands_the_number_without_another_frame(void) {
    /* A fresh session rather than the open one: the case above left its puck at the far end, and
     * this one is about where a press sends it from. */
    start_session((cf_size){WINDOW_WIDTH, WINDOW_HEIGHT});

    if (!reveal_to("send it", 40u)) {
        return;
    }

    tap("less motion");
    CF_CHECK(cf_reduces_motion(session), "the press wrote the preference the page reads");

    tap("send it");
    end_session();

    CF_CHECK(page_shows("settled at once: 360 of 360 points, and the page is at rest"),
             "the line carries the ask, the number it landed, and the rest that followed");
    CF_CHECK(frames_flushed == 0u, "the frame that aimed the tween was the frame that landed it");
    CF_CHECK(!cf_frame_requested(session), "and nothing was asked for after it");

    /* The other half of a switch is that it switches back: the same page, the same press, and the
     * trip is spread over frames again. Without this the case would pass for a page that never
     * animated at all. */
    tap("less motion");
    CF_CHECK(!cf_reduces_motion(session), "and turning it off writes the other answer");

    tap("bring it back");
    end_session();

    CF_CHECK(page_shows("0 of 360 points, and the page is at rest"),
             "the near end is where the trip went");
    CF_CHECK(frames_flushed > 1u, "and it took the frames more than one to get there");
}

/* The half the engine keeps its mark on, restated here so the case steps the time the rule has to
 * answer to rather than trusting a number it cannot read from outside src/node. */
#define CARET_HALF 0.53f

/*
 * Chapter twenty-one's claim is about the shell rather than the page: a field the keyboard stands
 * in leaves a wake behind so its mark can turn over, and a person who asked for less motion leaves
 * no wake while the mark itself stays. Neither half shows in one frame, so the case runs the time a
 * resting shell would have slept out and reads the two answers that are public: the deadline
 * standing after the frame, and the number of boxes the frame painted. The mark is the only box a
 * page turns over by itself, so the two halves of a blink differ by exactly one - which is what
 * makes the count a witness rather than a coincidence, and what tells the lit half from the dark
 * one without the case having to know which one the walk's own frames left the clock in.
 *
 * The chapter's switch is a button, and a press hands the keyboard to the box it lands on, so the
 * case gives it back to the field before it asks the field for anything. That is the point of the
 * last pair of assertions: less motion is not less keyboard.
 */
static void the_mark_that_stands_still_leaves_the_shell_no_wake(void) {
    start_session((cf_size){WINDOW_WIDTH, WINDOW_HEIGHT});

    if (!reveal_to("keep it still", REVEAL_MAX_STEPS)) {
        end_session();
        return;
    }

    CF_CHECK(!cf_frame_deadline(session).present,
             "a page with a field on it and no keyboard in it asks for nothing");

    /* The keyboard goes to the chapter's own box by its key: an empty field paints no word of its
     * own to press on, and a press would be a pointer story rather than this one. */
    cf_focus_key(session, cf_ctx_key(session, "caret-entry"));
    run_frame(1.0f / 60.0f);

    const cf_opt_seconds first = cf_frame_deadline(session);
    CF_CHECK(first.present, "the box holding the keyboard asks to be seen turn over");
    CF_CHECK(first.value > 0.0f && first.value <= CARET_HALF,
             "and asks for the remainder of the half it stands in, not for the next frame");
    const uint32_t one_phase = recorded_count;

    /* A whole half later the mark has turned over, and the frame is one box different. */
    run_frame(CARET_HALF);
    const uint32_t other_phase = recorded_count;
    CF_CHECK(cf_frame_deadline(session).present, "and the page still owes itself a look");
    CF_CHECK(one_phase + 1u == other_phase || other_phase + 1u == one_phase,
             "a half turns the mark over and costs exactly the box the mark is");
    const uint32_t lit = one_phase > other_phase ? one_phase : other_phase;

    /* The press has to land on the half where the mark is away: on the lit half there would be
     * nothing for the ask to put back, and the case would pass for a page that never had a clock at
     * all. A blink turns over every half, so one more frame is the most the parity the walk left
     * behind can cost. */
    uint32_t to_dark = 0u;

    while (recorded_count != lit - 1u && to_dark < 2u) {
        run_frame(CARET_HALF);
        to_dark++;
    }

    CF_CHECK(recorded_count == lit - 1u, "the press lands on the half the mark is away in");

    tap("keep it still");
    CF_CHECK(cf_reduces_motion(session), "the press put the ask where the engine reads it");
    CF_CHECK(page_reads("less motion is asked for"), "the line says which way the ask stands");

    /* The keyboard back, and the half runs: a clock still going would have taken the mark away on
     * the odd frame below, and a setter that left a dark half standing would show the mark gone
     * with the press that was meant to put it back. */
    cf_focus_key(session, cf_ctx_key(session, "caret-entry"));
    run_frame(1.0f / 60.0f);
    CF_CHECK(recorded_count == lit, "a mark caught mid-blink is put back rather than left away");
    CF_CHECK(!cf_frame_deadline(session).present, "and the shell is left no wake to honour");

    /* Asked on an odd and on an even number of halves: a clock still running would have turned the
     * mark over twice and asked for each turn, and only the odd frame tells a stopped clock from
     * one that happens to be lit again by the time the pair is over. */
    run_frame(CARET_HALF);
    CF_CHECK(recorded_count == lit, "the mark stands a whole half after the word");
    run_frame(CARET_HALF);
    CF_CHECK(recorded_count == lit, "and stands two halves after it, asked for nothing");
    CF_CHECK(!cf_frame_deadline(session).present, "and still nothing was asked of the shell");

    /* The ask was for less motion, not for less keyboard: the still box takes what it took before,
     * and taking it does not put the wake back. */
    step(typed_text("hi"));
    CF_CHECK(host.blink.length == 2u, "a field on a still page still takes the keys it took");
    CF_CHECK(!cf_frame_deadline(session).present, "and typing into it asks for nothing either");
    /* The bytes are a box of their own on the stream now, so the closing comparison runs against
     * this frame rather than against the empty one the mark was counted in. */
    const uint32_t held = recorded_count;

    /* The other way of the switch, which is the half that keeps the case from passing for a page
     * that never had a clock: the word withdrawn, the wake comes back and the mark turns over. */
    tap("keep it still");
    CF_CHECK(!cf_reduces_motion(session), "the same press turns the word back off");
    cf_focus_key(session, cf_ctx_key(session, "caret-entry"));
    run_frame(1.0f / 60.0f);
    CF_CHECK(cf_frame_deadline(session).present, "withdrawn, the ask leaves a wake again");
    run_frame(CARET_HALF);
    CF_CHECK(recorded_count == held - 1u, "and the half takes the box back off the stream");
    end_session();
}

/* How far the Tab ring may run before the case calls the walk a loop. The page's focusable boxes
 * grow with every chapter, so the number is a safety net with room rather than a census. */
#define TAB_WALK_LIMIT 40u

/* Chapter ten, and the ring the whole page is in: from a cold start the first
 * Tab stands the keyboard on the page's first control, the walk steps past the
 * chip that is switched off, reverse Tab walks back, and both the keys that ask
 * reach the chip the walk stopped on. One pointer press starts the chapter - the
 * rest of the session never touches the mouse. */
static void the_keyboard_walks_the_page_and_asks_where_it_stands(void) {
    start_session((cf_size){WINDOW_WIDTH, WINDOW_HEIGHT});

    step(tab_key(false));
    step(key_down(CF_KEY_ENTER));

    CF_CHECK(*click_count(session) == 1u,
             "a Tab from no focus stands on the first control the build wrote");

    if (!reveal_to("chip one", 40u)) {
        return;
    }

    tap("chip two");
    CF_CHECK(page_reads("the keyboard last asked: chip two"), "the click answered through the row");

    step(tab_key(false));
    step(key_down(CF_KEY_ENTER));

    CF_CHECK(page_reads("the keyboard last asked: chip three"),
             "the walk stepped past the switched-off chip and the key asked where it landed");

    step(tab_key(true));
    step(key_down(CF_KEY_SPACE));

    CF_CHECK(page_reads("the keyboard last asked: chip two"),
             "reverse Tab walks back and the space bar asks the same way Enter does");

    /* Onward from the second chip the ring runs out the rest of the page and comes back round to
     * its start. Stepping until the keyboard stands on the first control again is what keeps this
     * about the wrap rather than about how many controls were written below the chips: a chapter
     * added at either end lengthens the run without changing the rule, and asking every box on the
     * way would only prove that something down there answers a key. The limit is a safety net with
     * room for the chapters the page has grown since it was written, not a claim about their
     * number.
     */
    const uint32_t opener = cf_slot_named(session, cf_ctx_key(session, "count"));
    CF_CHECK(opener != CF_NO_LINK, "the control the walk started on is a box this frame laid");

    uint32_t around = 0u;

    do {
        step(tab_key(false));
        around++;
    } while (around < TAB_WALK_LIMIT && !cf_focused(session, cf_node_id(session, opener)));

    CF_CHECK(around < TAB_WALK_LIMIT, "a walk off the end of the page returns to its start");

    step(key_down(CF_KEY_ENTER));

    CF_CHECK(*click_count(session) == 2u,
             "and the box it came back to is the one the first chapter counts");
    CF_CHECK(!cf_frame_takes_text(session),
             "and the box it stopped on takes the keyboard without asking for one to show");

    end_session();
}

/* The other half of chapter ten: the box the keyboard stands on can stop being
 * declared, and the keyboard has to come back from that rather than be left holding a
 * slot no build answers. Only the first press is made by hand; after it the state can
 * move again solely because a key reached a box that takes it. */
static void the_box_that_closes_hands_the_keyboard_back(void) {
    start_session((cf_size){WINDOW_WIDTH, WINDOW_HEIGHT});

    if (!reveal_to("open the box", REVEAL_MAX_STEPS)) {
        end_session();
        return;
    }

    tap("open the box");
    CF_CHECK(*dialog_box(session), "the press declared the second control");
    CF_CHECK(page_shows("close the box"), "and the row reads it back");

    step(tab_key(false));
    step(key_down(CF_KEY_ENTER));

    CF_CHECK(!*dialog_box(session),
             "Tab walked from the opener onto the new control and the plain Enter asked it to go");
    CF_CHECK(!page_shows("close the box"), "the build stops declaring the box that answered");

    step(key_down(CF_KEY_ENTER));

    CF_CHECK(*dialog_box(session),
             "with no hand on the mouse the control comes back, so the keyboard is standing on the "
             "box it left");
    CF_CHECK(page_shows("close the box"), "and the row paints the control again");

    end_session();
}

/* The last chapter's button is the page's own way out. This harness is not a shell -
 * it runs the pipeline itself and never leaves on the ask - which is exactly why the
 * ask is readable here: it belongs to the context, not to whoever owns the window. */
static void the_page_can_ask_the_shell_to_leave(void) {
    start_session(current_size());

    /* Revealed by the line rather than the button: the line is under it, so a step
     * that reaches the line has the button well inside what a pointer can hit. */
    if (!reveal_to("nothing asked yet", REVEAL_MAX_STEPS)) {
        end_sessions();
        return;
    }

    CF_CHECK(!cf_quit_requested(session), "the chapters above the last one ask for nothing");

    if (tap("end the run")) {
        CF_CHECK(cf_quit_requested(session), "the press left the ask on the context");
        CF_CHECK(page_reads("the page has asked to be done"),
                 "and the chapter reads the ask back in its own line");
    }

    end_sessions();
}

static void a_narrow_window_reflows_without_spilling_geometry(void) {
    const cf_event hands[] = {
        (cf_event){.type = CF_EVENT_QUIT},
    };
    run_session((cf_size){WINDOW_MIN_WIDTH, WINDOW_MIN_HEIGHT}, hands, 1u);

    /* At 360x240 the page viewport shows the header, the first card's edge
     * and the row gaps between them: enough commands to prove the paint
     * walk did not stop after the header, and no assertion here needs a
     * count the layout could not reasonably produce. */
    CF_CHECK(recorded_count > 5u, "the page still paints at the smallest window");

    /* The header's own words wrap into per-line text commands at a narrow
     * offer, so the hunt is a prefix - the first word arriving on a line
     * that could not hold the whole phrase is still the header painting
     * its name rather than a card or a chapter. */
    bool found = false;
    (void)find_text_prefix("cform", &found);
    CF_CHECK(found, "the header holds its words at 360 points");
}

static void a_bigger_output_still_bounds_every_box(void) {
    const cf_event hands[] = {
        (cf_event){.type = CF_EVENT_QUIT},
    };
    run_session((cf_size){1600.0f, 1200.0f}, hands, 1u);

    bool found = false;
    (void)find_fill_rect(accept_bigger_fill, &found);

    CF_CHECK(found, "the scroller fills the bigger output");
}

/* The inspector overlay is added inside cf_app_run, not cf_frame_run, so
 * this case drives the shell twice - once plain, once with F12 down - and
 * compares the two submits. The recorder keeps only what the last submit
 * handed it, so each run gets a fresh arena clear.
 *
 * cf_app_run drains its poll queue before every paint, so a script that
 * quits at position zero would exit without a frame. The helper holds
 * QUIT back until the poll has been asked a few times past the drained
 * queue - enough for at least one paint to happen before the shell reads
 * the ask. */
static uint32_t shell_at;
static const cf_event *shell_events;
static uint32_t shell_len;
static uint32_t shell_idle;
static cf_size shell_offer;

#define SHELL_PAINTS_BEFORE_QUIT 4u

static bool shell_poll(void *user_data, cf_event *out) {
    (void)user_data;

    if (shell_at < shell_len) {
        *out = shell_events[shell_at++];
        return true;
    }

    if (shell_idle >= SHELL_PAINTS_BEFORE_QUIT) {
        *out = (cf_event){.type = CF_EVENT_QUIT};
        return true;
    }

    ++shell_idle;
    return false;
}

static cf_size shell_surface_cb(void *user_data) {
    (void)user_data;
    return shell_offer;
}

static uint32_t shell_run(const cf_event *events, uint32_t count, cf_recorder *recorder,
                          cf_arena *store) {
    cf_arena_clear(store);
    recorder->arena = store;
    recorder->count = 0u;
    recorder->capacity = 0u;
    recorder->commands = NULL;

    cf_backend backend = cf_backend_recorder(recorder);
    backend.create_texture = fake_create_texture;
    backend.poll_event = shell_poll;
    backend.surface = shell_surface_cb;

    shell_events = events;
    shell_len = count;
    shell_at = 0u;
    shell_idle = 0u;
    shell_offer = current_size();

    cf_app_run(&(cf_app_config){.build = build,
                                .build_user_data = &host,
                                .backend = backend,
                                .theme = host.theme,
                                .fonts = &host.body});

    return recorder->count;
}

static void the_inspector_lays_its_numbers_over_the_page(void) {
    static cf_arena store;
    static cf_recorder plain_rec;
    static cf_recorder shown_rec;

    if (!cf_arena_init(&store, SCENARIO_ARENA_BYTES)) {
        CF_CHECK(false, "the recorder's store starts");
        return;
    }

    host.theme = cf_theme_default();
    gallery_host_open(&host, mono_font, mono_font);
    current_viewport = (cf_rect){0.0f, 0.0f, WINDOW_WIDTH, WINDOW_HEIGHT};

    /* QUIT is never in the event script; shell_poll synthesises it once
     * the queue drains past the paint count the shell needs to see. */
    const cf_event plain[] = {
        (cf_event){.type = CF_EVENT_POINTER_MOVE, .position = {200.0f, 200.0f}},
    };
    const cf_event shown[] = {
        (cf_event){.type = CF_EVENT_KEY_DOWN, .key = CF_KEY_F12},
    };

    const uint32_t without = shell_run(plain, 1u, &plain_rec, &store);
    const uint32_t with = shell_run(shown, 1u, &shown_rec, &store);

    /* The recorder's count sums every frame cf_app_run drew; with the
     * inspector on, the same frames emit more commands per frame because
     * the panel adds its own text lines. */
    CF_CHECK(without > 0u, "the plain shell paints a frame");
    CF_CHECK(with > without, "the panel adds its lines to the frame");

    bool numbers_seen = false;

    for (uint32_t i = 0u; i < shown_rec.count && !numbers_seen; ++i) {
        const cf_command command = shown_rec.commands[i];

        numbers_seen = command.kind == CF_COMMAND_TEXT && command.text.chars != NULL &&
                       command.text.length >= 5u && memcmp(command.text.chars, "nodes", 5) == 0;
    }

    CF_CHECK(numbers_seen, "the numbers name themselves in the stream");

    cf_arena_free(&store);
}

/*
 * The bridge a screen reader would be.
 *
 * Everything below is what a host outside the framework could do with the walk alone: ask after a
 * frame, copy the announcements out into its own table, and work out what moved by comparing two
 * asks by identity. Nothing here reads the painted stream, so a page that moved words from one box
 * to another would show up as a row whose name changed underneath an id the bridge was holding.
 */

#define SPOKEN_MAX 512u
#define SPOKEN_BYTES 48u

typedef struct announced {
    cf_id id;
    uint32_t slot;
    cf_access access;
    cf_announce announce;
    char name[SPOKEN_BYTES];
    char value[SPOKEN_BYTES];
    cf_id labelled_by;
    cf_id described_by;
    cf_id controls;
    cf_opt_u32 selection_start;
    cf_opt_u32 selection_end;
    uint32_t states;
    uint32_t actions;
    cf_rect rect;
} announced;

static announced spoken[SPOKEN_MAX];
static uint32_t spoken_count;

/* Copied out because the visit borrows: a bridge that means to read a name after the frame has gone
 * has to keep its own bytes, exactly as a build keeps its text in a buffer it owns. */
static void take_words(char *out, cf_string text) {
    const uint32_t length = text.chars != NULL && text.length < SPOKEN_BYTES - 1u
                                ? text.length
                                : (text.chars != NULL ? SPOKEN_BYTES - 1u : 0u);

    if (length != 0u) {
        memcpy(out, text.chars, length);
    }

    out[length] = '\0';
}

static void keep_the_visit(const cf_semantic *node, void *user_data) {
    (void)user_data;

    if (spoken_count == SPOKEN_MAX) {
        return;
    }

    announced *row = &spoken[spoken_count++];
    *row = (announced){.id = node->id,
                       .slot = node->slot,
                       .access = node->access,
                       .announce = node->announce,
                       .labelled_by = node->labelled_by,
                       .described_by = node->described_by,
                       .controls = node->controls,
                       .selection_start = node->selection_start,
                       .selection_end = node->selection_end,
                       .states = node->states,
                       .actions = node->actions,
                       .rect = node->rect};
    take_words(row->name, node->name);
    take_words(row->value, node->value);
}

/* Ask the walk what the frame a person is looking at announces. The page has been laid out and
 * painted before this runs, so the rects come from the same frame the paint read. */
static void ask_the_page(void) {
    spoken_count = 0u;
    cf_semantic_visit(session, keep_the_visit, NULL);
}

static const announced *row_with(const announced *rows, uint32_t count, cf_access access,
                                 const char *name) {
    for (uint32_t i = 0u; i < count; ++i) {
        if (rows[i].access == access && strcmp(rows[i].name, name) == 0) {
            return &rows[i];
        }
    }

    return NULL;
}

static const announced *row_by_id(const announced *rows, uint32_t count, cf_id id) {
    for (uint32_t i = 0u; i < count; ++i) {
        if (cf_id_equal(rows[i].id, id)) {
            return &rows[i];
        }
    }

    return NULL;
}

static const announced *heard_as(cf_access access, const char *name) {
    return row_with(spoken, spoken_count, access, name);
}

static uint32_t count_of_access(const announced *rows, uint32_t count, cf_access access) {
    uint32_t seen = 0u;

    for (uint32_t i = 0u; i < count; ++i) {
        seen += rows[i].access == access ? 1u : 0u;
    }

    return seen;
}

/* A row found by the beginning of its words, for the lines a page writes into a buffer of its own:
 * the copy is bounded, so an exact match would ask the case to know how long the sentence was
 * allowed to be. */
static const announced *heard_starting(const char *prefix) {
    const size_t length = strlen(prefix);

    for (uint32_t i = 0u; i < spoken_count; ++i) {
        if (strncmp(spoken[i].name, prefix, length) == 0) {
            return &spoken[i];
        }
    }

    return NULL;
}

static uint32_t count_of_announce(const announced *rows, uint32_t count, cf_announce level) {
    uint32_t seen = 0u;

    for (uint32_t i = 0u; i < count; ++i) {
        seen += rows[i].announce == level ? 1u : 0u;
    }

    return seen;
}

/* The box the frame says a pointer is resting on, the only way an outside reader can ask: the walk
 * carries the state, and a bridge that wants the hover tone has to take it from there. */
static const announced *first_hovered(void) {
    for (uint32_t i = 0u; i < spoken_count; ++i) {
        if ((spoken[i].states & (uint32_t)CF_SEMANTIC_HOVERED) != 0u) {
            return &spoken[i];
        }
    }

    return NULL;
}

/*
 * What the page says about itself, read the way an outside reader would read it. Every claim here
 * is the acceptance the roadmap sets for the bridge: a button's name comes from the label painted
 * on it, a field exports the bytes it holds along with the run a hand is holding, a box that
 * declared nothing is passed through rather than announced, and a control nobody named is announced
 * with nothing to say - which is the bug a person who cannot see the page cannot tell apart from a
 * control that is not there at all.
 */
static void a_bridge_hears_the_page_the_way_a_person_reads_it(void) {
    start_session((cf_size){WINDOW_WIDTH, WINDOW_HEIGHT});
    ask_the_page();

    CF_CHECK(spoken_count > 20u, "a whole page of controls is announced");
    CF_CHECK(count_of_access(spoken, spoken_count, CF_ACCESS_NONE) == 0u,
             "and no row of the reading is a box that declared nothing");

    const cf_tree *tree = cf_frame_tree(session);

    CF_CHECK(tree != NULL && spoken_count < tree->node_count,
             "the wrappers a layout needed stay out of the reading");

    const announced *count = heard_as(CF_ACCESS_BUTTON, "count");
    const announced *clear = heard_as(CF_ACCESS_BUTTON, "clear");

    CF_CHECK(count != NULL, "a button is announced by the words painted on it");
    CF_CHECK(clear != NULL, "and so is the one beside it");

    const announced *labelled =
        count != NULL ? row_by_id(spoken, spoken_count, count->labelled_by) : NULL;

    CF_CHECK(labelled != NULL && labelled->access == CF_ACCESS_LABEL,
             "the name came from a label the same reading carries, reachable by its id");
    CF_CHECK(labelled != NULL && !labelled->selection_start.present &&
                 !labelled->selection_end.present,
             "and text nobody types into is announced with no selection at all, rather than one "
             "sitting at offset zero");
    CF_CHECK(count != NULL && (count->actions & (uint32_t)CF_SEMANTIC_ACTIVATE) != 0u,
             "and the ask the frame really has is the one offered");

    bool painted = false;
    (void)find_text_rect(count != NULL ? count->name : "count", &painted);
    CF_CHECK(painted, "the words handed to a bridge are the words the page shows");

    CF_CHECK(heard_as(CF_ACCESS_IMAGE, "The cform mark") != NULL,
             "a picture is announced by the sentence its build wrote for it");
    CF_CHECK(count_of_access(spoken, spoken_count, CF_ACCESS_SCROLL_AREA) == 2u,
             "both boxes that scroll their content say so - the page and the pane in it");
    CF_CHECK(count_of_access(spoken, spoken_count, CF_ACCESS_LIST) == 1u,
             "and the list that holds the rows is announced as the run, above its items");

    /* Which words the page means to say again. Two boxes of the build carry a level and the walk
     * hands it to the lines that move, so a bridge knows what to watch for news without watching
     * the whole page for it. */
    const announced *refusal = heard_starting("the buffer holds");
    const announced *news = heard_starting("the page has made news");
    const announced *beside = heard_starting("and 0 of them");
    CF_CHECK(refusal != NULL && refusal->announce == CF_ANNOUNCE_ASSERTIVE,
             "the line that reports a key refused is the one worth interrupting for");
    CF_CHECK(count_of_announce(spoken, spoken_count, CF_ANNOUNCE_ASSERTIVE) == 1u,
             "and it is the only line on the page that says so");
    CF_CHECK(news != NULL && news->announce == CF_ANNOUNCE_POLITE,
             "the status line is covered by the box that holds it, having stated nothing itself");
    CF_CHECK(beside != NULL && beside->announce == CF_ANNOUNCE_POLITE,
             "and so is the line written beside it, which is what marking an area buys");
    CF_CHECK(count_of_announce(spoken, spoken_count, CF_ANNOUNCE_POLITE) == 2u,
             "only the two lines inside that region are watched, not the page around them");

    const announced *mute = NULL;

    for (uint32_t i = 0u; i < spoken_count && mute == NULL; ++i) {
        if (spoken[i].access == CF_ACCESS_BUTTON && spoken[i].name[0] == '\0') {
            mute = &spoken[i];
        }
    }

    CF_CHECK(mute != NULL && cf_id_is_none(mute->labelled_by),
             "the control nobody named is announced with nothing to say and no label behind it");

    /* The rows the list built rather than the rows the list holds: what a bridge is told about a
     * virtualized run is what this frame declared. */
    const uint32_t items = count_of_access(spoken, spoken_count, CF_ACCESS_ITEM);

    CF_CHECK(items > 0u && items < LIST_ROWS,
             "only the rows the frame built are announced as items of the list");

    /* The field the keyboard is standing on: its stated name, the bytes typed into it, the run the
     * caret marks, and the two states a reader needs to know where they are. */
    if (!focus_the_field()) {
        end_session();
        return;
    }

    step(typed_text("hi"));
    step(key_down(CF_KEY_LEFT));
    ask_the_page();

    const announced *entry = heard_as(CF_ACCESS_TEXT_BOX, "Display name");

    CF_CHECK(entry != NULL, "the field is announced by the name its build stated");
    CF_CHECK(entry != NULL && strcmp(entry->value, "hi") == 0, "and by the bytes it holds");
    CF_CHECK(entry != NULL && (entry->states & (uint32_t)CF_SEMANTIC_FOCUSED) != 0u,
             "with the keyboard standing on it");
    CF_CHECK(entry != NULL && (entry->states & (uint32_t)CF_SEMANTIC_EDITABLE) != 0u,
             "and the fact that a person can type into it");
    CF_CHECK(entry != NULL && (entry->actions & (uint32_t)CF_SEMANTIC_SET_VALUE) != 0u,
             "a bridge is offered the ask a field actually takes");
    CF_CHECK(entry != NULL && entry->selection_start.present && entry->selection_end.present &&
                 entry->selection_start.value == 1u && entry->selection_end.value == 1u,
             "and where the caret is, as offsets into the bytes");

    /* The six single-line boxes the page builds - chapter two's entry, chapter fourteen's
     * signature, chapter fifteen's box to compose in, chapter twenty-one's blinking field,
     * chapter twenty-two's value that reads from the other edge and chapter twenty-three's field
     * the louder marks are looked for in - beside the one field declared to break lines. Seven is
     * the whole page: a box that takes typed text and is not one of those is claiming something it
     * does not do. */
    CF_CHECK(count_of_access(spoken, spoken_count, CF_ACCESS_TEXT_BOX) == 7u,
             "every field the page builds answers, and no other box claims to take typed text");
    CF_CHECK(entry != NULL && entry->announce == CF_ANNOUNCE_NONE,
             "a field is not a news line: no region covers what a person is typing into");

    uint32_t focused = 0u;

    for (uint32_t i = 0u; i < spoken_count; ++i) {
        focused += (spoken[i].states & (uint32_t)CF_SEMANTIC_FOCUSED) != 0u ? 1u : 0u;
    }

    CF_CHECK(focused == 1u, "exactly one box holds the keyboard in the reading");

    end_session();
}

/*
 * Where the pointer rests, read the way an outside reader has to read it. The hit test answers the
 * box the pointer landed on - the words painted in the row - while the hover is booked on the box
 * that acts on the pointer, which is the row around them. A bridge never sees the first as hovered:
 * the walk is what tells it which box changed tone, and the row's own rect is what says so.
 */
static void a_bridge_hears_which_row_the_pointer_rests_on(void) {
    start_session((cf_size){WINDOW_WIDTH, WINDOW_HEIGHT});

    if (!reveal_to("row 0", REVEAL_MAX_STEPS)) {
        end_session();
        CF_CHECK(false, "the list came into the fold");
        return;
    }

    bool found = false;
    const cf_rect words = find_text_rect("row 0", &found);
    CF_CHECK(found, "the row's words read back");

    if (!found) {
        end_session();
        return;
    }

    const cf_point rest = {words.x + 5.0f, words.y + words.height / 2.0f};
    step(move_to(rest.x, rest.y));
    ask_the_page();

    const announced *hovered = first_hovered();

    CF_CHECK(hovered != NULL, "the walk names a box the pointer rests on");
    CF_CHECK(hovered != NULL && hovered->access == CF_ACCESS_ITEM,
             "and that box is a row of the list, not the label inside it");
    CF_CHECK(hovered != NULL && rests_inside(rest, hovered->rect),
             "the row it names holds the point the move carried");
    CF_CHECK(!cf_hovered(session, cf_hit_test(session, rest)),
             "the words the hit test answers wear no hover of their own");

    end_session();
}

/*
 * The other half of the agreement: a bridge does not rebuild its world each frame, it asks twice
 * and paints the difference. Identity is the store's generational id, so the box that stayed is the
 * same id saying the same words, the box that came is an id nothing was held for, and the box that
 * left is simply not answered - which is also why a row that later took the same slot cannot
 * inherit what the bridge knew about the one that went.
 */
static void a_bridge_asking_twice_sees_which_boxes_moved(void) {
    static announced before[SPOKEN_MAX];
    uint32_t before_count = 0u;

    start_session((cf_size){WINDOW_WIDTH, WINDOW_HEIGHT});

    if (!reveal_to("open the box", REVEAL_MAX_STEPS)) {
        end_session();
        return;
    }

    ask_the_page();
    CF_CHECK(spoken_count < SPOKEN_MAX, "the page fits the table a bridge would keep");
    memcpy(before, spoken, (size_t)spoken_count * sizeof before[0]);
    before_count = spoken_count;

    const announced *opener = row_with(before, before_count, CF_ACCESS_BUTTON, "open the box");

    CF_CHECK(opener != NULL, "the opener is announced before the box it adds exists");

    if (!tap("open the box")) {
        end_session();
        return;
    }

    ask_the_page();

    const announced *added = heard_as(CF_ACCESS_BUTTON, "close the box");

    CF_CHECK(added != NULL, "the control the page added is announced");
    CF_CHECK(added != NULL && row_by_id(before, before_count, added->id) == NULL,
             "under an id the earlier ask never heard, which is the whole of the notification");

    uint32_t retired = 0u;
    uint32_t reworded = 0u;

    for (uint32_t i = 0u; i < before_count; ++i) {
        const announced *still = row_by_id(spoken, spoken_count, before[i].id);

        if (still == NULL) {
            retired++;
        } else if (still->access != before[i].access || strcmp(still->name, before[i].name) != 0) {
            reworded++;
        }
    }

    CF_CHECK(retired == 0u, "nothing the page kept stopped being announced");
    CF_CHECK(reworded == 0u, "and every box that stayed says the words it said before");

    const cf_id gone = added != NULL ? added->id : CF_NO_ID;

    if (!tap("close the box")) {
        end_session();
        return;
    }

    ask_the_page();

    CF_CHECK(row_by_id(spoken, spoken_count, gone) == NULL,
             "the box that left is not answered at all rather than answered empty");

    const announced *kept = heard_as(CF_ACCESS_BUTTON, "open the box");

    CF_CHECK(kept != NULL && cf_id_equal(kept->id, opener != NULL ? opener->id : CF_NO_ID),
             "and the box that stayed through it all is the same box to the bridge");

    end_session();
}

/*
 * The live region read the way a bridge has to read it: ask, keep the identities, let the page move
 * the words inside the marked area, ask again. The lines that were watched are still there under
 * the ids they were watched at, answering differently, and the urgency the region was marked with
 * does not move with the news. That is a notification, handed over by a bridge that never looked at
 * the painted stream.
 */
static void the_boxes_inside_a_live_region_are_reheard_under_their_own_ids(void) {
    char news_words[SPOKEN_BYTES];
    char beside_words[SPOKEN_BYTES];
    char urgent_words[SPOKEN_BYTES];

    start_session((cf_size){WINDOW_WIDTH, WINDOW_HEIGHT});

    if (!reveal_to("make news", REVEAL_MAX_STEPS)) {
        end_session();
        return;
    }

    ask_the_page();

    const announced *news = heard_starting("the page has made news");
    const announced *beside = heard_starting("and 0 of them");
    const announced *urgent = heard_starting("the buffer holds");
    CF_CHECK(news != NULL && beside != NULL && urgent != NULL,
             "both lines of the region and the urgent line outside it are in the first reading");

    /* Kept by value: the next ask overwrites the table, and a bridge that meant to compare two
     * frames had to remember what it was told rather than point at it. */
    const cf_id news_id = news != NULL ? news->id : CF_NO_ID;
    const cf_id beside_id = beside != NULL ? beside->id : CF_NO_ID;
    const cf_id urgent_id = urgent != NULL ? urgent->id : CF_NO_ID;
    snprintf(news_words, sizeof news_words, "%s", news != NULL ? news->name : "");
    snprintf(beside_words, sizeof beside_words, "%s", beside != NULL ? beside->name : "");
    snprintf(urgent_words, sizeof urgent_words, "%s", urgent != NULL ? urgent->name : "");

    if (!tap("make news")) {
        end_session();
        return;
    }

    ask_the_page();

    const announced *again = row_by_id(spoken, spoken_count, news_id);
    const announced *mate = row_by_id(spoken, spoken_count, beside_id);
    const announced *steady = row_by_id(spoken, spoken_count, urgent_id);

    CF_CHECK(again != NULL && mate != NULL,
             "the page moved the words without retiring the boxes that carry them");
    CF_CHECK(again != NULL && again->announce == CF_ANNOUNCE_POLITE && mate != NULL &&
                 mate->announce == CF_ANNOUNCE_POLITE,
             "and the region still covers both of them at the level it was marked with");
    CF_CHECK(again != NULL && strcmp(again->name, news_words) != 0 && mate != NULL &&
                 strcmp(mate->name, beside_words) != 0,
             "both watched lines answer differently now, which is the delta asked for");
    CF_CHECK(again != NULL && strcmp(again->name, "the page has made news 1 times") == 0,
             "and they answer with what happened, not with that something happened");
    CF_CHECK(steady != NULL && steady->announce == CF_ANNOUNCE_ASSERTIVE &&
                 strcmp(steady->name, urgent_words) == 0,
             "the urgent line outside the region kept its words and its urgency alike");

    end_session();
}

/*
 * The relation as a bridge reads it: a name the build booked rather than a box it kept a pointer
 * to. The field points at the caption beside it, which no walk pairing a control with its own label
 * could find, and the button points at a note the page only declares once the press has asked for
 * it. Between the two readings the caption rewrote its own words and stayed the box the field names
 * - which is the whole reason the relation is a key and not an identity the build would have to
 * remember.
 */
static void a_relation_names_the_box_the_page_carries(void) {
    char caption_words[SPOKEN_BYTES];

    start_session((cf_size){WINDOW_WIDTH, WINDOW_HEIGHT});

    if (!reveal_to("toggle the note", REVEAL_MAX_STEPS)) {
        end_session();
        return;
    }

    ask_the_page();

    const announced *opener = heard_as(CF_ACCESS_BUTTON, "toggle the note");
    const announced *field = heard_as(CF_ACCESS_TEXT_BOX, "Signature");
    const announced *caption = heard_starting("Letters only");
    CF_CHECK(opener != NULL && field != NULL && caption != NULL,
             "the field, its caption and the button that has a note are all in the reading");
    CF_CHECK(field != NULL && caption != NULL && cf_id_equal(field->described_by, caption->id),
             "the field is read with the caption standing beside it, not inside it");
    CF_CHECK(opener != NULL && cf_id_is_none(opener->controls),
             "and the button whose note the page does not declare answers no box at all");

    /* Kept by value, because the next ask overwrites the table the first one filled. */
    const cf_id opener_id = opener != NULL ? opener->id : CF_NO_ID;
    const cf_id field_id = field != NULL ? field->id : CF_NO_ID;
    const cf_id caption_id = caption != NULL ? caption->id : CF_NO_ID;
    snprintf(caption_words, sizeof caption_words, "%s", caption != NULL ? caption->name : "");

    if (!tap("toggle the note")) {
        end_session();
        return;
    }

    ask_the_page();

    const announced *again = row_by_id(spoken, spoken_count, opener_id);
    const announced *note = heard_starting("the note the press");
    CF_CHECK(again != NULL && note != NULL, "the note joined the reading under an id of its own");
    CF_CHECK(again != NULL && note != NULL && cf_id_equal(again->controls, note->id),
             "and the relation the button stated a frame ago now answers that box");

    const announced *steady = row_by_id(spoken, spoken_count, field_id);
    const announced *moved = row_by_id(spoken, spoken_count, caption_id);
    CF_CHECK(steady != NULL && moved != NULL && cf_id_equal(steady->described_by, moved->id),
             "the field still names the same caption, whose words moved with the flag");
    CF_CHECK(moved != NULL && strcmp(moved->name, caption_words) != 0,
             "and it is the same box saying something different, not another box saying it");

    if (!tap("toggle the note")) {
        end_session();
        return;
    }

    ask_the_page();

    const announced *closed = row_by_id(spoken, spoken_count, opener_id);
    CF_CHECK(closed != NULL && cf_id_is_none(closed->controls),
             "putting the note away takes the relation back to no box as well");
    CF_CHECK(heard_starting("the note the press") == NULL,
             "and the note is not answered at all, rather than answered empty");

    end_session();
}

/*
 * Where this frame laid the box a chapter keyed. A box is found by the key its build was given
 * rather than by the size or the tone the theme's family states, so a design that moves the square
 * drives the same control here instead of reporting a hunt that no longer holds.
 */
static cf_rect box_keyed(const char *name, bool *found) {
    *found = false;

    const uint32_t slot = cf_slot_named(session, cf_ctx_key(session, name));

    if (slot == CF_NO_LINK) {
        return (cf_rect){0};
    }

    const cf_rect *rect = cf_frame_rect(session, slot);

    if (rect == NULL) {
        return (cf_rect){0};
    }

    *found = true;
    return *rect;
}

/* The tone the last frame filled that rect with: the resolver's answer for the states the box is
 * in, which is the only difference between a switch that is on and one that a page only believes
 * it is. */
static bool painted_tone(cf_rect rect, cf_color *out) {
    for (uint32_t i = recorded_count; i > 0u; --i) {
        const cf_command command = recorded[i - 1u];

        if (command.kind == CF_COMMAND_FILL && fabsf(command.rect.x - rect.x) < 0.5f &&
            fabsf(command.rect.y - rect.y) < 0.5f &&
            fabsf(command.rect.width - rect.width) < 0.5f &&
            fabsf(command.rect.height - rect.height) < 0.5f) {
            *out = command.color;
            return true;
        }
    }

    return false;
}

static bool grey_is(cf_color tone, uint8_t value) {
    return tone.red == value && tone.green == value && tone.blue == value;
}

/* The tone the last frame stroked that rect's edge with: the other half of what a design system
 * states about a box, and the half a table that separates surfaces by line rather than by fill
 * lives on. */
static bool painted_edge(cf_rect rect, cf_color *out) {
    for (uint32_t i = recorded_count; i > 0u; --i) {
        const cf_command command = recorded[i - 1u];

        if (command.kind == CF_COMMAND_BORDER && fabsf(command.rect.x - rect.x) < 0.5f &&
            fabsf(command.rect.width - rect.width) < 0.5f &&
            fabsf(command.rect.height - rect.height) < 0.5f) {
            *out = command.color;
            return true;
        }
    }

    return false;
}

/*
 * Chapter sixteen on the page a person would look at. The square is reached by the key its build
 * was given, its tone is read out of the stream the frame submitted, and the bit belongs to the
 * block the driver keeps - the three things the rule separates, checked where they meet. One click,
 * one key, a box that reports nothing and a box that answers nobody.
 */
static void the_switch_the_page_holds_moves_under_both_hands(void) {
    start_session((cf_size){WINDOW_WIDTH, WINDOW_HEIGHT});

    if (!reveal_to("mail me", REVEAL_MAX_STEPS)) {
        end_session();
        return;
    }

    bool found = false;
    const cf_rect mail = box_keyed("mail me", &found);
    CF_CHECK(found, "the box the build keyed is laid out on the chapter");

    cf_color tone = {0};
    CF_CHECK(painted_tone(mail, &tone), "and the square is a painted box");
    CF_CHECK(grey_is(tone, 250u), "off is the card's own tone, not the accent");
    CF_CHECK(!*switch_held(session), "and the bit the page holds has not been moved");

    step(press_at(mail.x + mail.width / 2.0f, mail.y + mail.height / 2.0f));
    step(release_at(mail.x + mail.width / 2.0f, mail.y + mail.height / 2.0f));

    CF_CHECK(*switch_held(session), "a release that started and ended inside moved the page's bit");
    const cf_rect lit = box_keyed("mail me", &found);
    CF_CHECK(painted_tone(lit, &tone), "and the frame that read the bit back filled the square");
    CF_CHECK(grey_is(tone, 23u), "and it filled it with the accent the theme has for on");
    CF_CHECK(page_reads("the page heard 1 ask"), "and the box told the page it had moved");

    /* What a reader who cannot see the accent is told about the same box: the name the build
     * stated, the state the page holds, and an ask - never a value to write into a bit. */
    ask_the_page();

    const announced *switched = heard_as(CF_ACCESS_CHECKBOX, "Email me when a release lands");

    CF_CHECK(switched != NULL, "a bridge hears the switch by the words its build wrote");
    CF_CHECK(switched != NULL && (switched->states & (uint32_t)CF_SEMANTIC_CHECKED) != 0u,
             "and that the bit it carries is on");
    CF_CHECK(switched != NULL && (switched->actions & (uint32_t)CF_SEMANTIC_ACTIVATE) != 0u,
             "and the ask the box really takes");
    CF_CHECK(switched != NULL && (switched->actions & (uint32_t)CF_SEMANTIC_SET_VALUE) == 0u,
             "and no value a bridge could write into it");

    /* The press booked the keyboard on the square as well, so the key door asks the same box the
     * hand just left - and the handler cannot tell the two apart. */
    step(key_down(CF_KEY_ENTER));

    CF_CHECK(!*switch_held(session), "Enter on the box holding the keyboard flipped the bit back");
    CF_CHECK(page_reads("the page heard 2 asks"),
             "and told the page the same way it tells a click");

    const cf_rect quiet = box_keyed("quiet", &found);
    CF_CHECK(found, "the box declared with nobody to tell is laid out among the others");

    step(press_at(quiet.x + quiet.width / 2.0f, quiet.y + quiet.height / 2.0f));
    step(release_at(quiet.x + quiet.width / 2.0f, quiet.y + quiet.height / 2.0f));

    CF_CHECK(*switch_unasked(session), "and a hand still moves its bit");
    CF_CHECK(painted_tone(quiet, &tone), "and the frame filled that square as well");
    CF_CHECK(grey_is(tone, 23u), "so the box reads as on for all that nobody was told");
    CF_CHECK(page_reads("the page heard 2 asks"),
             "while the count the page keeps stays where it is");

    const cf_rect closed = box_keyed("closed", &found);
    CF_CHECK(found, "the box the build switched off is laid out with the others");
    CF_CHECK(painted_tone(closed, &tone), "the switched-off box is painted too");
    CF_CHECK(grey_is(tone, 229u),
             "and it wears the tone the theme has for a control nobody reaches");

    step(press_at(closed.x + closed.width / 2.0f, closed.y + closed.height / 2.0f));
    step(release_at(closed.x + closed.width / 2.0f, closed.y + closed.height / 2.0f));

    CF_CHECK(!*switch_shut(session), "the pointer asks the switched-off box and moves nothing");
    CF_CHECK(page_reads("the page heard 2 asks"), "and the ask is not counted as one it heard");

    /* The keyboard's side of the same refusal: a box that answers no hand is out of the ring, so
     * the Tab that leaves the second square does not stand on it. The walk is then run on until it
     * comes back round to the control the first chapter counts - stepping until the count moves
     * keeps this about the skip and the wrap rather than about how many controls sit below this
     * chapter. */
    step(tab_key(false));

    const uint32_t shut_slot = cf_slot_named(session, cf_ctx_key(session, "closed"));
    CF_CHECK(shut_slot != CF_NO_LINK, "the switched-off box is laid where the walk would find it");
    CF_CHECK(!cf_focused(session, cf_node_id(session, shut_slot)),
             "and the ring stepped past a box that answers no hand");

    uint32_t around = 0u;

    while (*click_count(session) == 0u && around < TAB_WALK_LIMIT) {
        step(key_down(CF_KEY_ENTER));
        step(tab_key(false));
        around++;
    }

    CF_CHECK(around < TAB_WALK_LIMIT,
             "the walk comes round the page instead of stopping on the way");
    CF_CHECK(*click_count(session) == 1u, "and the key asked the box the wrapped walk reached");
    CF_CHECK(!*switch_shut(session), "while the box that was switched off holds no bit for it");

    end_session();
}

/*
 * Chapter seventeen on the page a person would look at. One press moves a bit the build reads, and
 * the frame that reads it is drawn out of the other table throughout: the square the family states,
 * the button that family pads, the words the build writes under them and the state a bridge is
 * handed all change in the one submitted frame, and change back in another. Nothing is reopened
 * between them, so there is no half-swapped frame for a person to explain.
 */
static void the_page_that_changes_its_mind_turns_whole_in_one_frame(void) {
    start_session((cf_size){WINDOW_WIDTH, WINDOW_HEIGHT});

    /* The line under the boxes is what the walk scrolls to: a painted box the viewport has no room
     * for is culled, so reaching the last row of the chapter is what puts all three of them where a
     * pointer can be laid and a tone can be read. */
    if (!reveal_to("built for a light page", REVEAL_MAX_STEPS)) {
        end_session();
        return;
    }

    /* The pointer goes somewhere that answers nothing before the tones are read: a button wears a
     * different fill under a hand in either system, and which one is being checked should not
     * depend on where a wheel happened to rest. */
    step(move_to(current_viewport.x + 4.0f, current_viewport.y + 4.0f));

    bool found = false;
    const cf_rect swap = box_keyed("other system", &found);
    CF_CHECK(found, "the box that swaps the page is laid out on its chapter");
    CF_CHECK(fabsf(swap.width - 20.0f) < 0.5f, "and it is the size the light family states");

    const cf_rect button = box_keyed("press me", &found);
    CF_CHECK(found, "the button beside it is laid out as well");
    const float roomy = button.height;
    cf_color tone = {0};
    CF_CHECK(painted_tone(button, &tone), "and the frame filled the button");
    CF_CHECK(grey_is(tone, 23u), "with the accent the light system has for it");
    CF_CHECK(page_reads("built for a light page on 20-point squares"),
             "the line under them is written out of the table the frame built from");

    step(press_at(swap.x + swap.width / 2.0f, swap.y + swap.height / 2.0f));
    step(release_at(swap.x + swap.width / 2.0f, swap.y + swap.height / 2.0f));

    /* Every number below comes off the one frame the release ran: the recorder holds only the last
     * submitted stream, and the semantic walk reads the last laid frame.
     * The pointer moves again because the swap reflows the page: a box that was under the hand is
     * not necessarily the same box now, and a fill read under a press would say nothing about the
     * theme. */
    step(move_to(current_viewport.x + 4.0f, current_viewport.y + 4.0f));

    const cf_rect dense = box_keyed("other system", &found);
    CF_CHECK(found, "the box that was pressed is still the box the page keyed");
    CF_CHECK(fabsf(dense.width - 16.0f) < 0.5f,
             "and the frame that heard the press laid it smaller");

    const cf_rect turned = box_keyed("press me", &found);
    CF_CHECK(found, "and the button is still the button");
    CF_CHECK(painted_tone(turned, &tone), "which the same frame filled out of the new table");
    CF_CHECK(grey_is(tone, 250u), "the other way round about the accent");
    /* The height rather than the width is where a denser pad is visible: the button stands in a
     * column, so its width is the card's cross axis stretched to and only its main axis is the
     * label plus the insets the theme stated. */
    CF_CHECK(fabsf((roomy - turned.height) - 4.0f) < 0.5f,
             "and four points of padding it never asked to lose");
    CF_CHECK(page_reads("built for a dark page on 16-point squares"),
             "while the line written in that same frame reads the new numbers with it");

    /* The other system is held to the same arithmetic as the shipped one, because a page that
     * changes its mind must not change it into a page nobody can read. The reading is taken off the
     * table the frame styled from rather than off the page's own paints: a swap that carries a
     * fill without carrying the tone that reads on it is the mistake the rule exists to catch. */
    const cf_theme *const other = cf_theme_of(session);
    CF_CHECK(other != NULL && cf_contrast(other->ink, other->body.background.value) >= 4.5f,
             "the other system's ink reads on its card");
    CF_CHECK(other != NULL && cf_contrast(other->muted, other->page.background.value) >= 4.5f,
             "and its secondary tone reads on its field");
    CF_CHECK(other != NULL &&
                 cf_contrast(other->variants[CF_ROLE_BUTTON].focused.border_color.value,
                             other->variants[CF_ROLE_BUTTON].base.background.value) >= 3.0f,
             "the ring a focused button wears stands off the fill it borders");
    CF_CHECK(other != NULL &&
                 cf_contrast(other->variants[CF_ROLE_FIELD].focused.caret.value,
                             other->variants[CF_ROLE_FIELD].base.background.value) >= 3.0f,
             "and the caret a focused field books stands out in its own well");
    /* The range chapter's note about this table: the filled part takes the ink this page turned its
     * text into, and #fafafa on #404040 is stated as 9.9:1. A note that quotes a ratio is a claim,
     * so the ratio is computed here off the table the frame styles from - a number nobody can check
     * is how a wrong one survives. */
    CF_CHECK(
        other != NULL &&
            fabsf(cf_contrast(other->ink, other->variants[CF_ROLE_SLIDER].base.background.value) -
                  9.9f) < 0.05f,
        "and the bar's filled part reads the 9.9:1 its note states");

    /* The bit belongs to the page and not to the theme, so the box that changed its own paint is
     * still on when a bridge is asked in the frame it changed in. */
    ask_the_page();

    const announced *swapped = heard_as(CF_ACCESS_CHECKBOX, "Read the page in the other system");
    CF_CHECK(swapped != NULL, "a bridge hears the box that changed the page's look");
    CF_CHECK(swapped != NULL && (swapped->states & (uint32_t)CF_SEMANTIC_CHECKED) != 0u,
             "and that it is still on, across the change of its own paint");

    step(press_at(dense.x + dense.width / 2.0f, dense.y + dense.height / 2.0f));
    step(release_at(dense.x + dense.width / 2.0f, dense.y + dense.height / 2.0f));

    const cf_rect back = box_keyed("other system", &found);
    CF_CHECK(found, "the box is a box on the way back too");
    CF_CHECK(fabsf(back.width - 20.0f) < 0.5f, "and it wears the first size again");
    CF_CHECK(page_reads("built for a light page on 20-point squares"),
             "the line reads whichever table the frame is building from, both ways round");

    end_session();
}

/*
 * Chapter twenty-three on the page a person would look at. The second shipped table is reached by
 * one bit, exactly as chapter seventeen's is, and the frame that reads it is drawn out of that
 * table throughout: the square the family states, the line it separates its surfaces with, the well
 * a field is filled with and the numbers the build writes under them. Where the table has no caller
 * outside its own tier it is a fixture rather than a shipped system, so this is the case that makes
 * the rest of them about a design a page can ask for.
 */
static void the_page_asked_louder_is_drawn_out_of_that_table(void) {
    start_session((cf_size){WINDOW_WIDTH, WINDOW_HEIGHT});

    /* The walk stops on the chapter's own line, whose first reading is the neutral scale's: 18.2:1
     * between the page's tone and its text, 19.0:1 between a field's well and the edge the keyboard
     * does not have to change to say it is there. Both figures are computed by the build, so the
     * needle is the shipped table's number rather than a word someone typed in. */
    if (!reveal_to("ink reads 18.2 on the page", REVEAL_MAX_STEPS)) {
        end_session();
        return;
    }

    /* Somewhere that answers nothing, so which system is being read does not depend on where a
     * wheel happened to rest: a hovered box wears another fill in either table. */
    step(move_to(current_viewport.x + 4.0f, current_viewport.y + 4.0f));

    bool found = false;
    const cf_rect ask = box_keyed("ask louder", &found);
    CF_CHECK(found, "the box that asks for the louder table is laid out on its chapter");
    CF_CHECK(fabsf(ask.width - 20.0f) < 0.5f, "and it wears the size the shipped scale states");

    const cf_rect press = box_keyed("make it louder", &found);
    CF_CHECK(found, "the button beside it is laid out as well");
    cf_color tone = {0};
    CF_CHECK(painted_tone(press, &tone), "and the frame filled it");
    CF_CHECK(grey_is(tone, 23u), "with the accent the neutral scale has for it");

    const cf_rect entry = box_keyed("loud-entry", &found);
    CF_CHECK(found, "the field the marks are looked for in is laid out too");
    CF_CHECK(painted_tone(entry, &tone), "and the frame filled it with the well its family states");
    CF_CHECK(grey_is(tone, 250u), "the near-white of the scale the page starts in");
    cf_color edge = {0};
    CF_CHECK(painted_edge(entry, &edge), "and drew its edge");
    CF_CHECK(grey_is(edge, 212u),
             "a tone a hair off its own well, which is the separation the louder table gives up");

    step(press_at(ask.x + ask.width / 2.0f, ask.y + ask.height / 2.0f));
    step(release_at(ask.x + ask.width / 2.0f, ask.y + ask.height / 2.0f));
    step(move_to(current_viewport.x + 4.0f, current_viewport.y + 4.0f));

    /* A pointer moved again because the frame reflows: the box a hand let go of is not necessarily
     * the same box, and a fill read under a press would say nothing about the table. */
    const cf_theme *const loud = cf_theme_of(session);
    CF_CHECK(loud == cf_theme_high_contrast(),
             "the frame after the bit styles from the second shipped table");

    const cf_rect struck = box_keyed("ask louder", &found);
    CF_CHECK(found, "the box that asked is still the box the page keyed");
    CF_CHECK(fabsf(struck.width - 24.0f) < 0.5f,
             "and the louder family states a bigger square to strike");

    const cf_rect button = box_keyed("make it louder", &found);
    CF_CHECK(found && painted_tone(button, &tone),
             "the same frame filled the button out of the new table");
    CF_CHECK(grey_is(tone, 0u), "and the accent it wears is the darkest tone the table owns");

    const cf_rect well = box_keyed("loud-entry", &found);
    CF_CHECK(found && painted_tone(well, &tone), "and the field's well");
    CF_CHECK(grey_is(tone, 255u),
             "a page's own white, since a fill a hair off white is no boundary");
    CF_CHECK(painted_edge(well, &edge), "while its edge is drawn as loudly as its fill is quiet");
    CF_CHECK(grey_is(edge, 0u), "black, which is the separation this table chooses over tone");

    CF_CHECK(page_reads("ink reads 21.0 on the page and the mark 6.6 on its well"),
             "and the line under them reports the ratios of the table it was written from");

    /* Ask for both systems at once and the contrast wins, because it is the ask made for a reason a
     * hand cannot see around: the dark table is this page's own demonstration of a second system,
     * and the frame that heard the other press is still built out of the louder one. */
    if (!reveal_to("built for a light page", REVEAL_MAX_STEPS)) {
        end_session();
        return;
    }

    const cf_rect swap = box_keyed("other system", &found);
    CF_CHECK(found, "the box that asks for the page's dark table is laid out on its chapter");
    step(press_at(swap.x + swap.width / 2.0f, swap.y + swap.height / 2.0f));
    step(release_at(swap.x + swap.width / 2.0f, swap.y + swap.height / 2.0f));

    CF_CHECK(cf_theme_of(session) == loud,
             "and the louder ask still holds the frame that heard it");

    /* The ask is handed back from the chapter that made it, so the walk has to reach that line
     * again before a pointer can be put on the box. */
    if (!reveal_to("ink reads 21.0 on the page", REVEAL_MAX_STEPS)) {
        end_session();
        return;
    }

    const cf_rect off = box_keyed("ask louder", &found);
    CF_CHECK(found, "the box that asked is still on the page two chapters later");
    step(press_at(off.x + off.width / 2.0f, off.y + off.height / 2.0f));
    step(release_at(off.x + off.width / 2.0f, off.y + off.height / 2.0f));

    const cf_theme *const darker = cf_theme_of(session);
    CF_CHECK(darker != NULL && darker != loud && darker->ink.red > 127u,
             "and the page turns over to the table it had also been asked for");

    if (!reveal_to("ink reads 20.1 on the page", REVEAL_MAX_STEPS)) {
        end_session();
        return;
    }

    CF_CHECK(page_reads("ink reads 20.1 on the page and the mark 19.0 on its well"),
             "with the numbers of that third table in its line");

    end_session();
}

/*
 * The box the last frame filled with that tone along the bar: the filled part in the ink the page
 * reads by, or the mark in the card's own tone. Bounded across the bar and only asked to overlap it
 * down the page, because the mark is the one part that rides proud of its track by design. A part
 * that collapsed to nothing paints no command at all - a mark with no area covers no pixel - so a
 * false answer here means either the part was never drawn or it was drawn empty, and the number the
 * page holds is what tells those apart.
 */
static bool painted_part(cf_rect bar, cf_color tone, cf_rect *out) {
    for (uint32_t i = recorded_count; i > 0u; --i) {
        const cf_command command = recorded[i - 1u];

        if (command.kind != CF_COMMAND_FILL || command.color.red != tone.red ||
            command.color.green != tone.green || command.color.blue != tone.blue) {
            continue;
        }

        if (command.rect.x >= bar.x - 0.01f &&
            command.rect.x + command.rect.width <= bar.x + bar.width + 0.01f &&
            rects_overlap(command.rect, bar)) {
            *out = command.rect;
            return true;
        }
    }

    return false;
}

/* Whether the whole mark lies along the bar rather than hanging off an end of it. */
static bool mark_on_bar(cf_rect mark, cf_rect bar) {
    return mark.x >= bar.x - 0.01f && mark.x + mark.width <= bar.x + bar.width + 0.01f;
}

/*
 * The chapter's whole strip inside the fold. A bar the viewport cuts is still laid and still has a
 * rect, so a rect read there is not a bar a pointer can be put on, and the line the page writes
 * under the three of them is what the tier hunts - all four have to be reachable at once for a
 * press and a reading to belong to the same frame. The walk ends when the bars stop climbing, which
 * is the page running out of document rather than this file running out of a number to count to.
 */
static bool reveal_bars(void) {
    float above = -1.0f;

    for (uint32_t n = 0u; n < 96u; ++n) {
        bool found = false;
        const cf_rect volume = box_keyed("volume", &found);
        const cf_rect blend = box_keyed("blend", &found);
        const cf_rect frozen = box_keyed("frozen", &found);

        if (reaches_pointer(volume) && reaches_pointer(blend) && reaches_pointer(frozen) &&
            page_reads("the page heard 0 moves")) {
            return true;
        }

        if (above >= 0.0f && volume.y >= above) {
            return false;
        }

        above = volume.y;

        if (!page_scroll_to((float)(n + 1u) * REVEAL_STEP_PX)) {
            return false;
        }
    }

    return false;
}

/*
 * Chapter eighteen on the page a person would look at. One float, held by the driver's block, is
 * read by the bar that paints itself, by the line the page writes about the moves it was told of,
 * by the number a bridge is handed and by the tone the frame filled out of the table it styled from
 * - five copies of one claim, checked where they meet.
 */
static void the_range_the_page_holds_moves_under_both_hands(void) {
    cf_rect filled = {0};
    cf_rect mark = {0};

    start_session((cf_size){WINDOW_WIDTH, WINDOW_HEIGHT});

    if (!reveal_bars()) {
        CF_CHECK(false, "the chapter's bars and its line can both be reached on the page");
        end_session();
        return;
    }

    const cf_theme *const theme = cf_theme_of(session);
    CF_CHECK(theme != NULL, "the bars are drawn out of the table the frame styles from");

    bool found = false;
    const cf_rect volume = box_keyed("volume", &found);
    const uint32_t slot = cf_slot_named(session, cf_ctx_key(session, "volume"));
    CF_CHECK(found && volume.width > 40.0f, "the bar the build keyed is laid wide enough to drag");
    CF_CHECK(slot != CF_NO_LINK, "and the bar is laid where a focus ask would find it");
    CF_CHECK(*range_held(session) == 40.0f, "the number starts where the page wrote it once");
    CF_CHECK(*range_asks(session) == 0u, "and nothing has been reported yet");

    /* The bar's own middle is the range's middle. The layout divides the width by the ratio the
     * number states and a press reads the ratio back off the same rect, so the geometric centre has
     * to land on fifty without this case writing either side of that arithmetic down. */
    step(press_at(volume.x + volume.width / 2.0f, volume.y + volume.height / 2.0f));

    CF_CHECK(*range_held(session) == 50.0f, "a hand at the middle moved the page's number");
    CF_CHECK(*range_asks(session) == 1u, "and the bar told the page once");
    CF_CHECK(page_reads("the page heard 1 move: 50"), "and the line under it says so");

    /* What the submitted stream drew is the number as a person sees it: the filled part has a depth
     * at all, it runs up to the mark, and the mark stands with its centre on the bar's. Read out of
     * the commands rather than off the tree, because the row's own alignment once gave the two
     * flexible boxes nothing to be as tall as and the bar painted a track nobody could see. */
    CF_CHECK(painted_part(volume, theme->ink, &filled), "and the frame painted the filled part");
    CF_CHECK(painted_part(volume, theme->page.background.value, &mark), "and the mark after it");
    CF_CHECK(filled.height > 0.0f, "the filled part is deep enough to be seen");
    CF_CHECK(rect_inside(filled, volume), "and it stays inside the bar it fills");
    CF_CHECK(fabsf(filled.x + filled.width - mark.x) < 1.0f, "and it runs up to the mark");
    CF_CHECK(fabsf(mark.x + mark.width / 2.0f - (volume.x + volume.width / 2.0f)) < 1.0f,
             "the middle of the range is drawn in the middle of the bar");

    /* Still held: the number follows the hand past either end and stops there, which is what a hand
     * that let go off the bar expects of a control it was still holding. The release comes last
     * because the hold is what carries these moves - a release first would end the drag it is meant
     * to describe. */
    step(move_to(volume.x + volume.width * 4.0f, volume.y + volume.height / 2.0f));

    CF_CHECK(*range_held(session) == 100.0f, "a drag off the far end stops at the end");

    step(move_to(volume.x - 300.0f, volume.y + volume.height / 2.0f));

    CF_CHECK(*range_held(session) == 0.0f, "and the same hand run back reads the other end");
    CF_CHECK(*range_asks(session) == 3u, "each move counted, and only the moves");

    step(release_at(volume.x - 300.0f, volume.y + volume.height / 2.0f));

    CF_CHECK(*range_asks(session) == 3u, "a release outside the box is not a further move");
    CF_CHECK(!cf_pressed(session, cf_node_id(session, slot)), "and the hold ends with it");
    CF_CHECK(!painted_part(volume, theme->ink, &filled),
             "the low end fills none of the bar, so it draws no ink for it at all");
    CF_CHECK(painted_part(volume, theme->page.background.value, &mark), "while the mark is drawn");
    CF_CHECK(mark_on_bar(mark, volume), "and the whole of it stays on the bar at the end");

    /* The keyboard takes the same route a platform's own control takes, and the count the page
     * keeps cannot tell the two hands apart. */
    cf_focus(session, cf_node_id(session, slot));

    step(key_down(CF_KEY_RIGHT));

    CF_CHECK(*range_held(session) == 5.0f, "one arrow is the step the page stated");

    step(key_down(CF_KEY_PAGE_UP));

    CF_CHECK(*range_held(session) == 55.0f, "and a Page key ten of them");
    CF_CHECK(*range_asks(session) == 5u, "told from the keyboard exactly as from the hand");

    /* A bar the build switched off answers neither hand, and the silent one moves its number
     * without moving the count - the separation the switch chapter draws, held over a line of
     * numbers. */
    const cf_rect frozen = box_keyed("frozen", &found);
    CF_CHECK(found && reaches_pointer(frozen), "the switched-off bar is laid with the others");

    step(press_at(frozen.x + frozen.width / 2.0f, frozen.y + frozen.height / 2.0f));
    step(release_at(frozen.x + frozen.width / 2.0f, frozen.y + frozen.height / 2.0f));

    CF_CHECK(*range_shut(session) == 7.0f, "and neither hand moved the number it refuses");

    const cf_rect blend = box_keyed("blend", &found);
    CF_CHECK(found && reaches_pointer(blend), "the bar declared with nobody to tell is laid too");

    step(press_at(blend.x + blend.width / 2.0f, blend.y + blend.height / 2.0f));

    CF_CHECK(*range_unasked(session) == 0.5f, "and a hand still moves its continuous number");
    CF_CHECK(*range_asks(session) == 5u, "while the count the page keeps stays where it is");

    /* What a reader who cannot see the bar is told about each of them. */
    ask_the_page();

    const announced *bar = heard_as(CF_ACCESS_SLIDER, "Volume, five at a time");
    CF_CHECK(bar != NULL, "a bridge hears the bar by the words its build wrote");
    CF_CHECK(bar != NULL && strcmp(bar->value, "55") == 0,
             "and the number the page holds now, in the widget's own words");
    CF_CHECK(bar != NULL && (bar->actions & (uint32_t)CF_SEMANTIC_SET_VALUE) != 0u,
             "offered a value to write, the ask a switch never had");
    CF_CHECK(bar != NULL && (bar->states & (uint32_t)CF_SEMANTIC_CHECKED) == 0u,
             "and nothing on or off said about a line of numbers");

    const announced *shut = heard_as(CF_ACCESS_SLIDER, "A bar the build switched off");
    CF_CHECK(shut != NULL && (shut->states & (uint32_t)CF_SEMANTIC_DISABLED) != 0u,
             "the switched-off bar is still a bar a bridge hears, and says it is off");
    CF_CHECK(shut != NULL && shut->actions == 0u, "and offers no ask the frame would refuse");

    end_session();
}

/*
 * The marks of the group chapter, found by the name their widget cuts: the group's name, a slash
 * and the option's number. Spelled out here rather than asked of the widget, so a scheme that
 * changed quietly fails a case instead of quietly moving the ring somewhere else.
 */
static cf_name speed_key(int value) {
    char key[16];

    if (snprintf(key, sizeof key, SPEED_GROUP "/%d", value) <= 0) {
        return CF_NO_NAME;
    }

    return cf_ctx_key(session, key);
}

static cf_id speed_id(int value) {
    const cf_name key = speed_key(value);

    return key == CF_NO_NAME ? cf_node_id(session, CF_NO_LINK)
                             : cf_node_id(session, cf_slot_named(session, key));
}

static cf_rect speed_mark(int value, bool *found) {
    const cf_name key = speed_key(value);
    const uint32_t slot = key == CF_NO_NAME ? CF_NO_LINK : cf_slot_named(session, key);
    const cf_rect *rect = slot == CF_NO_LINK ? NULL : cf_frame_rect(session, slot);

    *found = rect != NULL;
    return rect != NULL ? *rect : (cf_rect){0};
}

/* Whether the keyboard stands on one of the group's marks: the ring the widget asks for, read back
 * the way a person's focus would be read. */
static bool mark_holds_the_ring(int value) {
    const cf_name key = speed_key(value);
    const uint32_t slot = key == CF_NO_NAME ? CF_NO_LINK : cf_slot_named(session, key);

    return slot != CF_NO_LINK && cf_focused(session, cf_node_id(session, slot));
}

/*
 * The chapter's marks and its line in the fold together, for the same reason the bars are: a rect
 * the viewport cuts is still laid and still answers a name, so a press aimed there belongs to no
 * frame a person is looking at. The walk ends when the marks stop climbing, which is the page
 * running out of document rather than this file running out of a number to count to.
 */
static bool reveal_group(void) {
    float above = -1.0f;

    for (uint32_t n = 0u; n < 96u; ++n) {
        bool found = false;
        const cf_rect first = speed_mark(0, &found);
        const cf_rect last = speed_mark(2, &found);

        if (reaches_pointer(first) && reaches_pointer(last) &&
            page_reads("Fastest is the answer")) {
            return true;
        }

        if (above >= 0.0f && last.y >= above) {
            return false;
        }

        above = last.y;

        if (!page_scroll_to((float)(n + 1u) * REVEAL_STEP_PX)) {
            return false;
        }
    }

    return false;
}

/*
 * Chapter nineteen on the page a person would look at. One int, held by the driver's block, is read
 * by the three marks that paint themselves off it, by the ring the widget asks for, by the line the
 * page writes about the picks it was told of and by the state a bridge is handed - five copies of
 * one claim, checked where they meet. A hand picks, a key walks, the page switches an answer off,
 * and the page moves the number itself with no control answering anything.
 */
static void the_group_the_page_holds_is_one_answer_with_three_faces(void) {
    cf_rect dot = {0};

    start_session((cf_size){WINDOW_WIDTH, WINDOW_HEIGHT});

    if (!reveal_group()) {
        CF_CHECK(false, "the chapter's marks and its line can both be reached on the page");
        end_session();
        return;
    }

    const cf_theme *const theme = cf_theme_of(session);
    CF_CHECK(theme != NULL, "the marks are drawn out of the table the frame styles from");

    bool found = false;
    const cf_rect first = speed_mark(0, &found);
    const cf_rect middle = speed_mark(1, &found);
    const cf_rect last = speed_mark(2, &found);
    CF_CHECK(first.width > 4.0f && middle.width > 4.0f && last.width > 4.0f,
             "all three marks are laid out, whichever of them the page's number names");
    CF_CHECK(*group_answer(session) == 0, "and the number starts at the group's first option");
    CF_CHECK(*group_picks(session) == 0u, "with nothing reported to the page yet");

    /* One stop for three boxes, read out of what the frame announces rather than by counting Tabs:
     * the answer is the box the keyboard can stand on, and the marks beside it are not. */
    ask_the_page();

    const announced *held = heard_as(CF_ACCESS_RADIO, "Fastest");
    const announced *second = heard_as(CF_ACCESS_RADIO, "Standard");
    const announced *third = heard_as(CF_ACCESS_RADIO, "Economy");

    CF_CHECK(held != NULL && second != NULL && third != NULL,
             "a bridge hears every mark by the name its build wrote, not by the caption beside it");
    CF_CHECK(count_of_access(spoken, spoken_count, CF_ACCESS_RADIO) == SPEED_OPTIONS,
             "and three marks are all the group declares");
    CF_CHECK(held != NULL && (held->states & (uint32_t)CF_SEMANTIC_CHECKED) != 0u,
             "the answer carries the state and the mark beside it does not");
    CF_CHECK(second != NULL && (second->states & (uint32_t)CF_SEMANTIC_CHECKED) == 0u,
             "and so does the one the page has not picked");
    CF_CHECK(held != NULL && (held->states & (uint32_t)CF_SEMANTIC_FOCUSABLE) != 0u,
             "the answer is the one box the keyboard can stand on");
    CF_CHECK(second != NULL && (second->states & (uint32_t)CF_SEMANTIC_FOCUSABLE) == 0u,
             "while the rest are reached by walking the group, not by walking the page");
    CF_CHECK(heard_as(CF_ACCESS_GROUP, "Delivery speed") != NULL,
             "the box the options belong to is announced as the group it says it is");

    CF_CHECK(!painted_part(last, theme->ink, &dot),
             "a mark nobody has picked draws nothing inside itself");

    /* A hand picks the last mark: the number moves in the dispatch and the ring the widget asks for
     * lands in the frame after it, which is the frame this harness reads. */
    step(press_at(last.x + last.width / 2.0f, last.y + last.height / 2.0f));
    step(release_at(last.x + last.width / 2.0f, last.y + last.height / 2.0f));

    CF_CHECK(*group_answer(session) == 2, "a release that started and ended inside picked it");
    CF_CHECK(*group_picks(session) == 1u, "and the group told the page once");
    CF_CHECK(mark_holds_the_ring(2), "and the ring walked onto the mark the hand left");
    CF_CHECK(!mark_holds_the_ring(0), "leaving the mark it stood on behind");
    CF_CHECK(page_reads("Economy is the answer"), "the line under them reads the number back");

    CF_CHECK(painted_part(speed_mark(2, &found), theme->ink, &dot),
             "and the frame painted a mark inside the answer's ring");
    CF_CHECK(rect_inside(dot, last), "which stands inside the box it belongs to");
    CF_CHECK(fabsf(dot.x + dot.width / 2.0f - (last.x + last.width / 2.0f)) < 1.0f,
             "and sits centred on it, however the design system sizes the ring");

    /* An arrow off the last mark wraps to the first, taking the answer and the ring with it - which
     * is the whole of what makes a group one control: the next arrow continues from where this one
     * landed rather than from where the page started. */
    step(key_down(CF_KEY_DOWN));

    CF_CHECK(*group_answer(session) == 0, "an arrow off the end of the group wraps to its start");
    CF_CHECK(mark_holds_the_ring(0), "and the ring wraps with it");
    CF_CHECK(*group_picks(session) == 2u, "the move counted exactly as a click's would be");
    CF_CHECK(page_reads("Fastest is the answer"), "and the line is written from the same number");

    /* The page switching an answer off. The box is tapped rather than focused, because the point of
     * the chapter is that the build decides which options exist at all. */
    const cf_rect lock = box_keyed("speed shut", &found);
    CF_CHECK(found && reaches_pointer(lock), "the box that takes an answer away is laid too");

    step(press_at(lock.x + lock.width / 2.0f, lock.y + lock.height / 2.0f));
    step(release_at(lock.x + lock.width / 2.0f, lock.y + lock.height / 2.0f));

    CF_CHECK(*group_shut(session), "and a hand flipped it");
    CF_CHECK(*group_answer(session) == 0, "while the answer it switched off was nobody's");

    const cf_rect dead = speed_mark(1, &found);
    CF_CHECK(found && reaches_pointer(dead), "a switched-off mark is still laid where a hand aims");

    step(press_at(dead.x + dead.width / 2.0f, dead.y + dead.height / 2.0f));
    step(release_at(dead.x + dead.width / 2.0f, dead.y + dead.height / 2.0f));

    CF_CHECK(*group_answer(session) == 0, "and it picks nothing, since the press climbs past it");
    CF_CHECK(*group_picks(session) == 2u,
             "and nothing is reported for a control that answered none");

    /* The keyboard back on the answer, as a Tab or a press would leave it - the press above booked
     * the ring on the box it tapped - and then the arrow that lands on the switched-off mark. */
    cf_focus(session, speed_id(0));
    CF_CHECK(mark_holds_the_ring(0), "the ring stands on the answer the page holds");

    step(key_down(CF_KEY_DOWN));

    CF_CHECK(*group_answer(session) == 1,
             "an arrow still walks onto the number that is switched off");
    CF_CHECK(*group_picks(session) == 3u,
             "and the move is reported as a pick, since the answer did change even though the ring "
             "could not follow it");
    CF_CHECK(page_reads("Standard is the answer"), "and the line reads the answer the page holds");
    CF_CHECK(!mark_holds_the_ring(1),
             "while the ring it asked for is refused by a mark that answers no hand");
    CF_CHECK(!mark_holds_the_ring(0), "and the mark it came from is no longer the answer either");

    /* The button is the page deciding for itself. The mark and the line follow the number, and the
     * count the page keeps does not move, because no control was asked anything. */
    const cf_rect along = box_keyed("move it along", &found);
    CF_CHECK(found && reaches_pointer(along), "the button that moves the number is laid in reach");

    step(press_at(along.x + along.width / 2.0f, along.y + along.height / 2.0f));
    step(release_at(along.x + along.width / 2.0f, along.y + along.height / 2.0f));

    CF_CHECK(*group_answer(session) == 2, "and the page's own number moved");
    CF_CHECK(*group_picks(session) == 3u, "with no pick reported for a move no control answered");
    CF_CHECK(page_reads("Economy is the answer"), "the mark and the line following it together");
    CF_CHECK(painted_part(speed_mark(2, &found), theme->ink, &dot),
             "and the ring shows the answer");

    /* What a reader who cannot see the marks is handed once one of them has been taken away: the
     * box is still a radio, it says it is off, and it offers no ask the frame would drop. */
    ask_the_page();

    const announced *shut = heard_as(CF_ACCESS_RADIO, "Standard");
    CF_CHECK(shut != NULL && (shut->states & (uint32_t)CF_SEMANTIC_DISABLED) != 0u,
             "the switched-off mark is still a mark a bridge hears, and says it is off");
    CF_CHECK(shut != NULL && shut->actions == 0u, "and offers no ask the frame would refuse");

    const announced *again = heard_as(CF_ACCESS_RADIO, "Economy");
    CF_CHECK(again != NULL && (again->states & (uint32_t)CF_SEMANTIC_CHECKED) != 0u,
             "while the answer the page moved to is heard as the one that carries the state");

    end_session();
}

/*
 * The chapter's bars, its switch, its two buttons and its line in the fold together. A rect the
 * viewport cuts is still laid and still answers a name, so a press aimed there belongs to no frame
 * a person is looking at; and the bar's whole story is that the painted width, the written line and
 * the announced figure are readings of one number, which only holds when all of them are in the
 * frame being read. The walk ends when the first bar stops climbing, which is the page running out
 * of document rather than this file running out of a number to count to.
 */
static bool reveal_work(void) {
    float above = -1.0f;

    for (uint32_t n = 0u; n < 96u; ++n) {
        bool found = false;
        const cf_rect first = box_keyed("fetched", &found);
        const cf_rect second = box_keyed("quota", &found);
        const cf_rect third = box_keyed("stalled", &found);

        if (found && reaches_pointer(first) && reaches_pointer(second) && reaches_pointer(third) &&
            page_reads("the page holds") && page_reveals("do another chunk") &&
            page_reveals("begin again") && page_reveals("pause the work")) {
            return true;
        }

        if (above >= 0.0f && first.y >= above) {
            return false;
        }

        above = first.y;

        if (!page_scroll_to((float)(n + 1u) * REVEAL_STEP_PX)) {
            return false;
        }
    }

    return false;
}

/*
 * Chapter twenty on the page a person would look at. One float, held by the driver's block, is read
 * by the two bars that divide their widths by it, by the third that reports it while stopped, by
 * the line the page writes under them and by the figure a bridge is handed - five copies of one
 * claim, checked where they meet. Nothing a hand does to a bar is in that list, and the case is
 * where the chapter's rule that a bar answers nobody is checked on the real page rather than on a
 * fixture.
 */
static void the_bar_the_page_holds_reports_the_work_and_answers_nobody(void) {
    cf_rect filled = {0};
    cf_rect other = {0};

    start_session((cf_size){WINDOW_WIDTH, WINDOW_HEIGHT});

    if (!reveal_work()) {
        CF_CHECK(false, "the chapter's bars, boxes and line can all be reached on the page");
        end_session();
        return;
    }

    const cf_theme *const theme = cf_theme_of(session);
    CF_CHECK(theme != NULL, "the bars are drawn out of the table the frame styles from");

    bool found = false;
    const cf_rect fetched = box_keyed("fetched", &found);
    const cf_rect quota = box_keyed("quota", &found);
    const cf_rect stalled = box_keyed("stalled", &found);
    CF_CHECK(found && fetched.width > 40.0f && quota.width > 40.0f && stalled.width > 40.0f,
             "all three bars are laid wide enough to be read as lines");
    CF_CHECK(*work_done(session) == 0.0f, "the number starts where a zeroed block starts");

    /* The paint rule the chapter's begin-again button is for, met without pressing anything: a bar
     * that has done nothing has no filled part, and a part with no width covers no pixel, so the
     * frame spends no command on it. */
    CF_CHECK(!painted_part(fetched, theme->ink, &filled),
             "a bar with nothing fetched paints no filled part at all");
    CF_CHECK(painted_part(fetched, theme->variants[CF_ROLE_PROGRESS].base.background.value, &other),
             "while its well is painted, so the bar is there and empty rather than absent");

    CF_CHECK(tap("do another chunk"), "the box that moves the page's number is a button in reach");

    CF_CHECK(*work_done(session) == 20.0f, "and the page's own float moved by the chunk");
    CF_CHECK(page_reads("the page holds 20"), "the line under the bars reads the same float back");
    CF_CHECK(painted_part(fetched, theme->ink, &filled), "and the frame painted a filled part");
    CF_CHECK(rect_inside(filled, fetched), "which stays inside the bar it measures");
    CF_CHECK(fabsf(filled.width - (fetched.width - 2.0f) * 0.2f) < 0.5f,
             "a fifth of the way along, since the number is 20 of a hundred");
    CF_CHECK(painted_part(quota, theme->ink, &other), "the other bar reads the same number");
    CF_CHECK(fabsf(other.width - (quota.width - 2.0f) / 3.0f) < 0.5f,
             "and a third of it, because that one states sixty as its end");

    /* Two more chunks and the number stands on the smaller bar's end: the bar is whole and the page
     * has nothing to complain about. One more and it runs past the end, which is the case the
     * clamping claim is about - the page keeps its own arithmetic and the bar states its own. */
    CF_CHECK(tap("do another chunk"), "the same box again");
    CF_CHECK(tap("do another chunk"), "and once more, to stand on the smaller end");

    CF_CHECK(*work_done(session) == 60.0f, "the page's number is sixty now");
    CF_CHECK(painted_part(quota, theme->ink, &other), "and the shorter bar is painted");
    CF_CHECK(fabsf(other.width - (quota.width - 2.0f)) < 0.5f,
             "whole to its own edge, with nothing left ahead of the fill");

    CF_CHECK(tap("do another chunk"), "once more, past that end");

    CF_CHECK(*work_done(session) == 80.0f,
             "and the page holds more than the bar was shown to hold");
    CF_CHECK(page_reads("the page holds 80"),
             "the line under them quotes the float rather than either bar's end");

    ask_the_page();

    const announced *bar = heard_as(CF_ACCESS_PROGRESS, "Bytes fetched of a hundred");
    const announced *cap = heard_as(CF_ACCESS_PROGRESS, "The same work against an end it passed");
    CF_CHECK(
        bar != NULL && cap != NULL,
        "a bridge hears both bars by the words their build wrote, not the captions beside them");
    CF_CHECK(bar != NULL && strcmp(bar->value, "80") == 0, "the first is handed the number itself");
    CF_CHECK(cap != NULL && strcmp(cap->value, "60") == 0,
             "and the second its own end, which is the figure a person reading the bar is shown");
    CF_CHECK(cap != NULL && cap->actions == 0u,
             "and no bar is offered an ask, since nobody can set how far work has got");
    CF_CHECK(count_of_access(spoken, spoken_count, CF_ACCESS_PROGRESS) == 3u,
             "three bars are all the page declares, and none of them anywhere else");

    /* A box that answers no hand holds no ring, and the keyboard walking past it is what keeps a
     * bridge from being offered a control the page cannot serve. */
    const uint32_t slot = cf_slot_named(session, cf_ctx_key(session, "fetched"));
    const cf_id id = cf_node_id(session, slot);
    CF_CHECK(slot != CF_NO_LINK && !cf_id_is_none(id), "the bar the page keyed is the bar it kept");

    cf_focus(session, id);

    CF_CHECK(!cf_focused(session, id), "an ask to focus a bar by name is refused");

    step(key_down(CF_KEY_TAB));

    CF_CHECK(!cf_focused(session, id), "and Tab walked past it rather than onto it");

    step(press_at(fetched.x + fetched.width / 2.0f, fetched.y + fetched.height / 2.0f));
    step(release_at(fetched.x + fetched.width / 2.0f, fetched.y + fetched.height / 2.0f));

    CF_CHECK(*work_done(session) == 80.0f,
             "and a hand on the track moved nothing, since a bar writes its number nowhere");

    /* Stopped rather than emptied: the switch takes the bar out of the running without touching the
     * number it reports, so the tone steps back, the dump adds the word and the walk says off. The
     * box is pressed by its own key rather than by the caption beside it, since the words are drawn
     * outside the square and a press aimed there belongs to the card. */
    const cf_rect switch_box = box_keyed("work shut", &found);
    CF_CHECK(found && reaches_pointer(switch_box),
             "the box that stops the reporting is laid where a hand can reach it");

    step(press_at(switch_box.x + switch_box.width / 2.0f, switch_box.y + switch_box.height / 2.0f));
    step(release_at(switch_box.x + switch_box.width / 2.0f,
                    switch_box.y + switch_box.height / 2.0f));

    CF_CHECK(*work_shut(session), "and a hand flipped it");
    CF_CHECK(page_reads("the page holds 80, and the work is paused"),
             "the line reads the same number and the new state of the work together");

    ask_the_page();

    const announced *held = heard_as(CF_ACCESS_PROGRESS, "A bar the page stopped reporting");
    CF_CHECK(held != NULL, "the stopped bar is still a bar a bridge hears");
    CF_CHECK(held != NULL && (held->states & (uint32_t)CF_SEMANTIC_DISABLED) != 0u,
             "and it says it is off rather than vanishing from the walk");
    CF_CHECK(held != NULL && strcmp(held->value, "80") == 0,
             "with the number it held when the page stopped reporting it");

    const cf_rect stopped = box_keyed("stalled", &found);
    CF_CHECK(found && reaches_pointer(stopped),
             "and the stopped bar is still laid where a hand could aim");
    CF_CHECK(
        painted_part(stopped, theme->variants[CF_ROLE_PROGRESS].disabled.background.value, &other),
        "its well stepped back to the tone every stopped family in the table wears");
    CF_CHECK(
        !painted_part(stopped, theme->variants[CF_ROLE_PROGRESS].base.background.value, &other),
        "which is not the tone the two running bars wear");

    CF_CHECK(tap("begin again"), "the box that starts the work over is in reach");

    CF_CHECK(*work_done(session) == 0.0f, "and the page's number is back at nothing");
    CF_CHECK(page_reads("the page holds 0"), "the line follows it there");
    CF_CHECK(!painted_part(fetched, theme->ink, &filled),
             "so the running bar paints no filled part again");
    CF_CHECK(!painted_part(stopped, theme->ink, &filled),
             "and the stopped one costs no command for work it is no longer reporting");

    end_session();
}

/*
 * Chapter twenty-two on the page a person would look at. The face the page carries draws Latin as
 * one stretch, so its sentence arrives as a single command either way and what moves is where that
 * command sits inside the box the column laid: the ink leaves the box's left edge and ends at its
 * right one, while the box keeps the rect it had. The field below is the same claim with a mark
 * attached - the buffer, the offset the caret stands at and the box around it all stay put, and
 * only the edge the ink is measured from turns. The keys are the chapter's other half: an arrow
 * names a side of the band and the paragraph says which way its letters lie along it.
 */
static bool reveal_reading(void) {
    float above = -1.0f;

    for (uint32_t n = 0u; n < 96u; ++n) {
        bool found = false;
        const cf_rect band = box_keyed("rtl-words", &found);
        const cf_rect entry = box_keyed("rtl-entry", &found);
        const cf_rect flip = box_keyed("rtl-flip", &found);

        if (found && reaches_pointer(band) && reaches_pointer(entry) && reaches_pointer(flip) &&
            page_reads("the value holds") && page_reveals("turn the reading round")) {
            return true;
        }

        if (above >= 0.0f && band.y >= above) {
            return false;
        }

        above = band.y;

        if (!page_scroll_to((float)(n + 1u) * REVEAL_STEP_PX)) {
            return false;
        }
    }

    return false;
}

/* The one text command that carries `chars` whole, which is what a line of a single stretch costs.
 */
static cf_command command_holding(const char *chars) {
    const size_t want = strlen(chars);

    for (uint32_t i = 0u; i < recorded_count; ++i) {
        const cf_command command = recorded[i];

        if (command.kind == CF_COMMAND_TEXT && command.text.chars != NULL &&
            command.text.length == (uint32_t)want && memcmp(command.text.chars, chars, want) == 0) {
            return command;
        }
    }

    return (cf_command){0};
}

/*
 * One claim checked five ways: the rect the column laid, the command the frame painted inside it,
 * the bytes the driver's block holds, the line the page writes under the box and the order two
 * arrows take. Nothing here needs the letters to travel - the paragraph's edge, the mark's edge and
 * the keys all follow the same stated direction.
 */
static void the_paragraph_the_page_turns_keeps_its_box_and_moves_its_ink(void) {
    start_session((cf_size){WINDOW_WIDTH, WINDOW_HEIGHT});

    if (!reveal_reading()) {
        CF_CHECK(false,
                 "the chapter's line, box, switch and report can all be reached on the page");
        end_session();
        return;
    }

    bool found = false;
    const cf_rect band = box_keyed("rtl-words", &found);
    const cf_rect entry = box_keyed("rtl-entry", &found);
    CF_CHECK(found && band.width > 100.0f && entry.width > 100.0f,
             "the sentence and the box under it are both laid wide enough to have two edges");

    const uint32_t bytes = host.rtl.length;
    const uint32_t mark = host.rtl.caret;
    CF_CHECK(bytes == 10u && mark == bytes,
             "the chapter opens on a seeded value with its mark past the last byte");

    const cf_command sentence = command_holding(rtl_words);
    const cf_command value = command_holding(rtl_value);
    CF_CHECK(sentence.text.chars != NULL, "the page paints the sentence as one run of one face");
    CF_CHECK(value.text.chars != NULL && rect_inside(value.rect, entry),
             "and the field's value inside the box the widget was given");
    CF_CHECK(!sentence.rtl && !value.rtl,
             "a paragraph the page has not turned yet carries no letter that travels to the left");
    CF_CHECK(fabsf(sentence.rect.x - band.x) < 0.5f,
             "the ink begins at the box's left edge while the page reads to the right");
    /* The insets agree rather than the numbers matching: the box the field paints in carries the
     * padding its family states, and which side of it the ink stands off is the claim. */
    CF_CHECK(fabsf((value.rect.x - entry.x) -
                   (entry.x + entry.width - (value.rect.x + value.rect.width))) > 1.0f,
             "so the value stands at the near edge of its box rather than between the two");

    CF_CHECK(
        page_reads("the value holds 10 bytes with its mark at 10, and the paragraph runs to the "
                   "right"),
        "the line under the box states the buffer, the offset and the edge together");

    /* Turn the reading. The press lands on the square by its key: the caption beside it belongs to
     * the card rather than to the box. */
    const cf_rect flip = box_keyed("rtl-flip", &found);
    CF_CHECK(found && reaches_pointer(flip), "the box that turns the paragraph is in reach");
    step(press_at(flip.x + flip.width / 2.0f, flip.y + flip.height / 2.0f));
    step(release_at(flip.x + flip.width / 2.0f, flip.y + flip.height / 2.0f));

    CF_CHECK(*rtl_page(session), "and a hand flipped the bit the page holds");

    const cf_rect turned = box_keyed("rtl-words", &found);
    CF_CHECK(fabsf(turned.x - band.x) < 0.01f && fabsf(turned.width - band.width) < 0.01f,
             "the box the column laid did not move by a point");

    const cf_command now = command_holding(rtl_words);
    CF_CHECK(now.text.chars != NULL && fabsf(now.rect.width - sentence.rect.width) < 0.01f,
             "the sentence is still one command, measured to the width it had");
    CF_CHECK(!now.rtl,
             "and its letters still travel to the right, inside a paragraph that does not");
    CF_CHECK(fabsf(now.rect.x + now.rect.width - (turned.x + turned.width)) < 0.5f,
             "while its ink ends at the box's right edge, which is where that paragraph begins");

    const cf_command held = command_holding(rtl_value);
    CF_CHECK(held.text.chars != NULL, "the turned page still paints the value as one command");
    CF_CHECK(rect_inside(held.rect, entry), "and still inside the box the widget was given");
    /* The box's own inset, read off the frame that ran before the turn: the theme gives the field
     * the same padding on both sides, so an inset that matches across the turn is the ink standing
     * off the edge the paragraph starts at rather than the edge it happens to be near. */
    CF_CHECK(
        fabsf((entry.x + entry.width - (held.rect.x + held.rect.width)) -
              (value.rect.x - entry.x)) < 0.5f,
        "and its inset from the edge the paragraph now starts at is the one it had from the edge "
        "it used to");
    CF_CHECK(held.rect.x > value.rect.x + 1.0f,
             "while the ink itself crossed the box to the edge that turned");

    CF_CHECK(host.rtl.length == bytes && host.rtl.caret == mark,
             "while the buffer and the offset the caret stands at are untouched");
    CF_CHECK(
        page_reads("the value holds 10 bytes with its mark at 10, and the paragraph runs to the "
                   "left"),
        "and only the last reading in the line moved");

    /* The keyboard goes in by the box's key: where a press would land is a story about the glyph,
     * and this one is about which way the keys reach along the value. */
    cf_focus_key(session, cf_ctx_key(session, "rtl-entry"));
    run_frame(1.0f / 60.0f);
    const cf_id box = cf_node_id(session, cf_slot_named(session, cf_ctx_key(session, "rtl-entry")));
    CF_CHECK(cf_focused(session, box), "the keyboard stands on the box the page keyed");

    /* The mark sits past the last byte, so the key naming the end of an RTL line has nowhere
     * further to go and the one naming its start steps back along the buffer. */
    step(key_down(CF_KEY_LEFT));
    CF_CHECK(host.rtl.caret == mark,
             "a key toward the end of the value asks for nothing it does not have");
    step(key_down(CF_KEY_RIGHT));
    CF_CHECK(
        host.rtl.caret == mark - 1u,
        "while the key naming the band's right side reaches back toward the start of the bytes");

    /* And the erase key travels with its arrow rather than naming a side: the mark stands before
     * the last byte, and the letter that goes is the one the reading says is behind it. */
    step(key_down(CF_KEY_BACKSPACE));
    CF_CHECK(
        host.rtl.length == bytes - 1u && host.rtl.caret == bytes - 1u,
        "backspace drops the letter ahead of the mark, which is the one a hand walking left has "
        "been leaving behind");
    CF_CHECK(host.rtl_chars[host.rtl.length - 1u] != '6',
             "so what the buffer ends with now is not the letter that was there");

    /* Turn it back and the same key reaches the other way along the same bytes. */
    step(press_at(flip.x + flip.width / 2.0f, flip.y + flip.height / 2.0f));
    step(release_at(flip.x + flip.width / 2.0f, flip.y + flip.height / 2.0f));
    CF_CHECK(!*rtl_page(session), "the same press turns the reading back");

    /* The press that turned the switch was aimed at a box that answers, so it took the keyboard
     * with it; the arrows below are about the paragraph and go back in by the box's key. */
    cf_focus_key(session, cf_ctx_key(session, "rtl-entry"));
    run_frame(1.0f / 60.0f);
    CF_CHECK(cf_focused(session, box), "the keyboard stands on the value's box again");

    step(key_down(CF_KEY_LEFT));
    CF_CHECK(host.rtl.caret == bytes - 2u,
             "and with the paragraph reading to the right again, that key steps toward the start");

    const cf_command back = command_holding(rtl_words);
    CF_CHECK(back.text.chars != NULL && fabsf(back.rect.x - band.x) < 0.5f,
             "the sentence is laid at the box's left edge again, with no byte of it rewritten");

    end_session();
}

/* The page is declared from the block its driver handed the run: the faces it
 * measures with, the buffers its fields write into and the line a handler says
 * back all live there. A frame handed nothing instead states no page at all - a
 * header with no face to measure would paint a box with words nobody can read -
 * and the page returns whole the frame the block comes back. */
static void a_page_handed_no_host_states_nothing(void) {
    start_session((cf_size){WINDOW_WIDTH, WINDOW_HEIGHT});

    CF_CHECK(page_shows("cform gallery"), "the page names itself when its host is in hand");

    cf_command_list bare = {0};
    cf_frame_run(session, build, NULL, current_size(), 1.0f / 60.0f, &bare);
    record_frame(&bare);

    uint32_t letters = 0u;
    for (uint32_t i = 0u; i < recorded_count; ++i) {
        if (recorded[i].kind == CF_COMMAND_TEXT) {
            ++letters;
        }
    }

    CF_CHECK(letters == 0u, "handed no host the frame paints no text, rather than half a page");
    CF_CHECK(!page_shows("cform gallery"), "and the header the page is known by is not among them");

    cf_command_list back = {0};
    cf_frame_run(session, build, &host, current_size(), 1.0f / 60.0f, &back);
    record_frame(&back);
    CF_CHECK(page_shows("cform gallery"), "and the page is whole again the frame its host returns");

    end_session();
}

int main(void) {
    printf("gallery headless\n");

    CF_RUN(the_page_fills_the_recorder);
    CF_RUN(a_click_counts_and_a_clear_ends_the_count);
    CF_RUN(a_switched_off_button_takes_no_click);
    CF_RUN(a_focused_field_takes_what_the_keyboard_wrote);
    CF_RUN(the_gallery_field_trades_bytes_with_the_host_it_names);
    CF_RUN(the_gallery_field_walks_its_own_typing_back);
    CF_RUN(the_gallery_field_steps_a_word_and_holds_the_value);
    CF_RUN(the_gallery_field_edits_a_joined_picture_as_one_character);
    CF_RUN(the_gallery_field_decides_a_run_the_method_hands_it);
    CF_RUN(the_gallery_page_lays_its_strip_where_the_shell_is_told);
    CF_RUN(the_gallery_field_says_what_it_had_no_room_for);
    CF_RUN(the_gallery_field_saves_on_enter_and_types_a_space);
    CF_RUN(the_gallery_page_hears_the_value_move_and_not_the_caret);
    CF_RUN(the_two_modes_answer_the_same_keys_differently);
    CF_RUN(the_narrow_button_pins_the_well_and_the_lines_follow);
    CF_RUN(the_wheel_walks_the_page_it_lands_on);
    CF_RUN(the_panel_keeps_its_own_wheel_and_reveals_its_rows);
    CF_RUN(a_lost_pointer_ends_the_drag_the_thumb_held);
    CF_RUN(the_list_builds_only_the_rows_the_viewport_shows);
    CF_RUN(the_chips_leave_their_number_in_the_state_the_build_reads);
    CF_RUN(the_badge_switch_moves_it_and_the_logo_still_paints);
    CF_RUN(a_press_sends_the_puck_and_the_page_stops_asking_when_it_lands);
    CF_RUN(asking_for_less_motion_lands_the_number_without_another_frame);
    CF_RUN(the_mark_that_stands_still_leaves_the_shell_no_wake);
    CF_RUN(the_keyboard_walks_the_page_and_asks_where_it_stands);
    CF_RUN(the_box_that_closes_hands_the_keyboard_back);
    CF_RUN(the_page_can_ask_the_shell_to_leave);
    CF_RUN(a_narrow_window_reflows_without_spilling_geometry);
    CF_RUN(a_bigger_output_still_bounds_every_box);
    CF_RUN(the_inspector_lays_its_numbers_over_the_page);
    CF_RUN(a_bridge_hears_the_page_the_way_a_person_reads_it);
    CF_RUN(a_bridge_hears_which_row_the_pointer_rests_on);
    CF_RUN(a_bridge_asking_twice_sees_which_boxes_moved);
    CF_RUN(the_boxes_inside_a_live_region_are_reheard_under_their_own_ids);
    CF_RUN(a_relation_names_the_box_the_page_carries);
    CF_RUN(the_switch_the_page_holds_moves_under_both_hands);
    CF_RUN(the_page_that_changes_its_mind_turns_whole_in_one_frame);
    CF_RUN(the_page_asked_louder_is_drawn_out_of_that_table);
    CF_RUN(the_range_the_page_holds_moves_under_both_hands);
    CF_RUN(the_group_the_page_holds_is_one_answer_with_three_faces);
    CF_RUN(the_bar_the_page_holds_reports_the_work_and_answers_nobody);
    CF_RUN(the_paragraph_the_page_turns_keeps_its_box_and_moves_its_ink);
    CF_RUN(a_page_handed_no_host_states_nothing);

    end_sessions();
    return CF_REPORT();
}
