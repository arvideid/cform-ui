#include <stdio.h>
#include <string.h>

#include "cf/backend.h"
#include "cform_test.h"

/* The commands the store asks for before it grows for the first time. */
#define FIRST_CAPACITY 64u

static cf_arena store;

static cf_command fill_at(float x, float y, float width, float height, uint8_t red) {
    return (cf_command){.kind = CF_COMMAND_FILL,
                        .rect = (cf_rect){.x = x, .y = y, .width = width, .height = height},
                        .color = (cf_color){red, 0u, 0u, 255u}};
}

static int log_count;

static void count_backend_logs(cf_log_channel channel, const char *message, void *user_data) {
    (void)message;
    (void)user_data;

    if (channel == CF_LOG_BACKEND) {
        log_count++;
    }
}

static void a_recorder_holds_the_last_submitted_stream(void) {
    cf_recorder recorder = {.arena = &store};
    const cf_backend backend = cf_backend_recorder(&recorder);

    CF_CHECK(backend.abi_version == CF_BACKEND_ABI_VERSION, "the backend speaks the current ABI");

    const cf_command stream[] = {fill_at(0.0f, 0.0f, 10.0f, 10.0f, 1u),
                                 fill_at(20.0f, 0.0f, 10.0f, 10.0f, 2u)};
    backend.submit(backend.user_data, stream, 2u);

    CF_CHECK(recorder.count == 2u, "the recorder holds what was submitted");
    CF_CHECK(recorder.commands[0].rect.width == 10.0f, "the command is copied, not borrowed");
    CF_CHECK(recorder.commands[0].color.red == 1u, "the first command is first");
    CF_CHECK(recorder.commands[1].color.red == 2u, "the second follows it");

    const cf_command next[] = {fill_at(0.0f, 0.0f, 40.0f, 10.0f, 3u)};
    backend.submit(backend.user_data, next, 1u);

    CF_CHECK(recorder.count == 1u, "a submit replaces the frame, it does not append");
    CF_CHECK(recorder.commands[0].color.red == 3u, "the new frame is the one held");
}

static void an_idle_frame_leaves_the_recorder_empty(void) {
    cf_recorder recorder = {.arena = &store};
    const cf_backend backend = cf_backend_recorder(&recorder);

    backend.submit(backend.user_data, NULL, 0u);
    CF_CHECK(recorder.count == 0u, "an empty stream submits nothing");

    const cf_command stream[] = {fill_at(0.0f, 0.0f, 10.0f, 10.0f, 1u)};
    backend.submit(backend.user_data, stream, 1u);
    CF_CHECK(recorder.count == 1u, "a frame was held, to see what an idle frame does to it");

    backend.submit(backend.user_data, NULL, 0u);
    CF_CHECK(recorder.count == 0u, "an idle frame empties the recorder");
}

static void a_recorder_grows_its_store_by_doubling(void) {
    cf_recorder recorder = {.arena = &store};
    const cf_backend backend = cf_backend_recorder(&recorder);

    cf_command stream[FIRST_CAPACITY + 1u];

    /* Counted from one rather than zero: a slot the growth lost reads as all
     * zeros, and a stream that starts at zero cannot tell that apart. */
    for (uint32_t i = 0u; i < FIRST_CAPACITY + 1u; ++i) {
        stream[i] = fill_at(0.0f, 0.0f, 1.0f, 1.0f, (uint8_t)(i + 1u));
    }

    backend.submit(backend.user_data, stream, FIRST_CAPACITY + 1u);

    CF_CHECK(recorder.count == FIRST_CAPACITY + 1u,
             "a stream past the first doubling is held whole");
    CF_CHECK(recorder.capacity >= FIRST_CAPACITY + 1u, "the store grew to fit");
    CF_CHECK(recorder.commands[0].color.red == 1u, "the start of the stream rode the growth");
    CF_CHECK(recorder.commands[FIRST_CAPACITY - 1u].color.red == (uint8_t)FIRST_CAPACITY,
             "the last command before the growth rode it too");
    CF_CHECK(recorder.commands[FIRST_CAPACITY].color.red == (uint8_t)(FIRST_CAPACITY + 1u),
             "the end of the stream rode the growth");
}

static void a_text_commands_bytes_move_into_the_recorders_arena(void) {
    cf_recorder recorder = {.arena = &store};
    const cf_backend backend = cf_backend_recorder(&recorder);

    char bytes[] = "held line";
    const cf_command stream[] = {{.kind = CF_COMMAND_TEXT,
                                  .rect = {.x = 0.0f, .y = 0.0f, .width = 40.0f, .height = 20.0f},
                                  .color = {1u, 2u, 3u, 255u},
                                  .text = {bytes, 9u},
                                  .font = {0},
                                  .ellipsis = false}};
    backend.submit(backend.user_data, stream, 1u);

    bytes[0] = 'x'; /* the source dies with the frame that borrowed it */

    CF_CHECK(recorder.count == 1u, "the text command is held");
    CF_CHECK(recorder.commands[0].text.length == 9u, "the line's length rode the copy");
    CF_CHECK(recorder.commands[0].text.chars[0] == 'h', "the bytes were copied, not borrowed");
    CF_CHECK(recorder.commands[0].text.chars[8] == 'e', "the whole line moved");
}

/*
 * A session and not a submit: every frame replaces the one before it, so the bytes a frame
 * copies have to come back from the frame it replaced. A recorder that only reset its count
 * would answer the first frames and then start truncating in the middle of a session, and the
 * test reading a late frame would find a stream with the text fallen out of it.
 */
static void a_session_of_frames_keeps_the_whole_last_frame(void) {
    cf_arena arena;
    CF_CHECK(cf_arena_init(&arena, 8192u), "the case needs room for one frame and its lines");
    cf_recorder recorder = {.arena = &arena};
    const cf_backend backend = cf_backend_recorder(&recorder);

    char bytes[] = "a line every frame copies again";
    const cf_command stream[] = {
        fill_at(0.0f, 0.0f, 10.0f, 10.0f, 1u),
        {.kind = CF_COMMAND_TEXT,
         .rect = {0.0f, 0.0f, 160.0f, 20.0f},
         .color = {1u, 2u, 3u, 255u},
         .text = {bytes, sizeof bytes - 1u},
         .font = {0},
         .ellipsis = false},
    };
    const uint32_t per_frame = 2u;

    backend.submit(backend.user_data, stream, per_frame);
    CF_CHECK(recorder.count == per_frame, "the first frame is held whole");
    const size_t held = arena.used;

    for (uint32_t frame = 1u; frame < 200u; ++frame) {
        backend.submit(backend.user_data, stream, per_frame);
    }

    CF_CHECK(recorder.count == per_frame, "the last frame holds as many commands as the first");
    CF_CHECK(recorder.commands[0u].color.red == 1u, "and begins where that frame began");
    CF_CHECK(recorder.commands[1u].kind == CF_COMMAND_TEXT,
             "the line is still the command the frame put there");
    CF_CHECK(recorder.commands[1u].text.length == sizeof bytes - 1u,
             "and still carries the length it was submitted with");
    CF_CHECK(recorder.commands[1u].text.chars[0] == 'a' &&
                 recorder.commands[1u].text.chars[30] == 'n',
             "the whole line reads back out of the store");
    CF_CHECK(arena.used == held, "the store costs one frame, not the session that used it");

    cf_arena_free(&arena);
}

static void a_stream_that_does_not_fit_is_truncated_and_said_so(void) {
    cf_recorder recorder = {0};
    const cf_backend backend = cf_backend_recorder(&recorder);

    /* The first doubling fits exactly; the second ask has no room left. */
    cf_arena tiny;
    CF_CHECK(cf_arena_init(&tiny, (size_t)FIRST_CAPACITY * sizeof(cf_command)),
             "the test needs an arena sized for one doubling");

    recorder.arena = &tiny;

    log_count = 0;
    cf_log_install(count_backend_logs, NULL);

    cf_command stream[100u];

    for (uint32_t i = 0u; i < 100u; ++i) {
        stream[i] = fill_at(0.0f, 0.0f, 1.0f, 1.0f, 1u);
    }

    backend.submit(backend.user_data, stream, 100u);

    CF_CHECK(recorder.count == FIRST_CAPACITY, "the commands that fit stay in the recorder");
    CF_CHECK(log_count == 1, "the truncation is reported once on the backend channel");

    cf_arena_free(&tiny);
    cf_log_install(NULL, NULL);
}

static void a_backend_that_is_not_there_submits_nothing(void) {
    cf_recorder recorder = {0};
    const cf_backend without_arena = cf_backend_recorder(&recorder);

    const cf_command stream[] = {fill_at(0.0f, 0.0f, 10.0f, 10.0f, 1u)};
    without_arena.submit(without_arena.user_data, stream, 1u);

    CF_CHECK(recorder.count == 0u, "a recorder with no arena holds nothing");

    const cf_backend without_recorder = cf_backend_recorder(NULL);
    without_recorder.submit(without_recorder.user_data, stream, 1u);
    without_recorder.present(without_recorder.user_data);
}

/* A cursor is not part of a frame: the stream is the recorder's per submit and the
 * shape is the device's until the shell names another. Keeping them apart is what lets
 * a test read the shell's decision rather than the frame's. */
static void the_recorder_keeps_the_shape_it_was_asked_for(void) {
    cf_recorder recorder = {.arena = &store};
    const cf_backend backend = cf_backend_recorder(&recorder);

    CF_CHECK(backend.set_cursor != NULL, "the scripted device offers a cursor");
    CF_CHECK(recorder.cursor == CF_CURSOR_DEFAULT, "and starts on the shape a window opens with");

    backend.set_cursor(backend.user_data, CF_CURSOR_TEXT);
    CF_CHECK(recorder.cursor == CF_CURSOR_TEXT, "the ask is kept, not drawn");

    const cf_command stream[] = {fill_at(0.0f, 0.0f, 10.0f, 10.0f, 1u)};
    backend.submit(backend.user_data, stream, 1u);
    CF_CHECK(recorder.cursor == CF_CURSOR_TEXT, "a frame does not put the arrow back");

    /* Still no uploads and no device state: the cursor is a shape, not a resource the
     * host has to hand back. */
    CF_CHECK(backend.release_texture == NULL && backend.destroy == NULL,
             "and it still claims no resource it never took");

    backend.set_cursor(NULL, CF_CURSOR_POINTER);
}

/* The keyboard's service is the other ask that outlives the frame it arrived in: a
 * submit empties the stream and leaves the answer standing, so a test reads the
 * shell's decision instead of the page's, and a device with no keyboard to show is
 * asked the same way a device with no pointer is. */
static void the_recorder_keeps_the_text_input_ask(void) {
    cf_recorder recorder = {.arena = &store};
    const cf_backend backend = cf_backend_recorder(&recorder);

    CF_CHECK(backend.set_text_input != NULL, "the scripted device offers the keyboard slot");
    CF_CHECK(!recorder.text_input, "and starts with no keyboard asked for");

    backend.set_text_input(backend.user_data, true);
    CF_CHECK(recorder.text_input, "the ask is kept rather than acted on");

    const cf_command stream[] = {fill_at(0.0f, 0.0f, 10.0f, 10.0f, 1u)};
    backend.submit(backend.user_data, stream, 1u);
    CF_CHECK(recorder.count == 1u && recorder.text_input,
             "the stream a submit refills says nothing about the ask");

    backend.set_text_input(backend.user_data, false);
    CF_CHECK(!recorder.text_input, "and the next answer replaces the one it holds");

    backend.set_text_input(NULL, true);
}

/*
 * The candidate box outlives the frame the way the keyboard ask does, and for the same reason:
 * an input method's window stays where it was put until something moves it, so the recorder's
 * answer is the state a test reads rather than a command that passed by. The empty rect matters
 * most - it is how a page says it stopped deciding, and a device left holding a box would stand
 * its candidates over a field that no longer needs them.
 */
static void the_recorder_keeps_the_candidate_box(void) {
    cf_recorder recorder = {.arena = &store};
    const cf_backend backend = cf_backend_recorder(&recorder);

    CF_CHECK(backend.set_candidate_rect != NULL, "the scripted device offers the candidate slot");
    CF_CHECK(recorder.candidate.width == 0.0f && recorder.candidate.height == 0.0f,
             "and starts with nothing being decided");

    backend.set_candidate_rect(backend.user_data, (cf_rect){40.0f, 20.0f, 30.0f, 20.0f});
    CF_CHECK(recorder.candidate.x == 40.0f && recorder.candidate.width == 30.0f &&
                 recorder.candidate.height == 20.0f,
             "the box is kept with the numbers it was given");

    const cf_command stream[] = {fill_at(0.0f, 0.0f, 10.0f, 10.0f, 1u)};
    backend.submit(backend.user_data, stream, 1u);
    CF_CHECK(recorder.count == 1u && recorder.candidate.height == 20.0f,
             "a submit says nothing about the box the page was holding");

    backend.set_candidate_rect(backend.user_data, (cf_rect){0.0f, 0.0f, 0.0f, 0.0f});
    CF_CHECK(recorder.candidate.width == 0.0f && recorder.candidate.x == 0.0f,
             "and the empty rect is kept as an answer too");

    backend.set_candidate_rect(NULL, (cf_rect){1.0f, 1.0f, 1.0f, 1.0f});
    CF_CHECK(recorder.candidate.width == 0.0f, "a device that is not there is not told");
}

/*
 * The wait is the one slot a headless run cannot be trusted to perform: a recorder that slept
 * would make every case that reaches it take a wall clock's worth of time to say nothing. So it
 * answers "nothing arrived" at once, and keeps the interval the shell asked for - which is how a
 * test tells a shell that slept from one that spun, neither of them visible in the stream.
 */
static void the_recorder_answers_a_wait_without_sleeping(void) {
    /* The shared store, like every case above it: a submit costs the arena the frame it holds,
     * so ten recorders over one store are ten frames' worth and not every frame they submitted. */
    cf_recorder recorder = {.arena = &store};
    const cf_backend backend = cf_backend_recorder(&recorder);

    CF_CHECK(backend.wait != NULL, "the scripted device offers the wait slot");
    CF_CHECK(recorder.waits == 0u && recorder.waited == 0.0f, "and starts having never been asked");

    CF_CHECK(!backend.wait(backend.user_data, 0.25f), "the wait answers that no event came");
    CF_CHECK(recorder.waits == 1u, "and says so without sleeping");
    CF_CHECK(recorder.waited == 0.25f, "keeping the length the shell asked to be gone for");

    /* A zero ask is a real answer and not an absence of one: the shell that has no
     * deadline is still the shell that would rather not spin. */
    CF_CHECK(!backend.wait(backend.user_data, 0.0f), "a wait with no length comes back too");
    CF_CHECK(recorder.waits == 2u && recorder.waited == 0.0f, "and states the length it was given");

    const cf_command stream[] = {fill_at(0.0f, 0.0f, 10.0f, 10.0f, 1u)};
    backend.submit(backend.user_data, stream, 1u);
    CF_CHECK(recorder.count == 1u, "the frame still leaves its one command behind");
    CF_CHECK(recorder.waits == 2u, "and the waits asked before it are no part of that stream");

    CF_CHECK(!backend.wait(NULL, 1.0f), "a device that is not there cannot be waited on");
    CF_CHECK(recorder.waits == 2u, "and is not counted as having been asked");
}

int main(void) {
    printf("backend record\n");
    /* Room for one store array per case plus the doubling this tier asks for: a submit costs
     * the arena the frame it holds, so nothing here grows with how many frames were run. */
    CF_CHECK(cf_arena_init(&store, 262144u), "the recorder needs an arena");

    CF_RUN(a_recorder_holds_the_last_submitted_stream);
    CF_RUN(an_idle_frame_leaves_the_recorder_empty);
    CF_RUN(a_recorder_grows_its_store_by_doubling);
    CF_RUN(a_text_commands_bytes_move_into_the_recorders_arena);
    CF_RUN(a_session_of_frames_keeps_the_whole_last_frame);
    CF_RUN(a_stream_that_does_not_fit_is_truncated_and_said_so);
    CF_RUN(a_backend_that_is_not_there_submits_nothing);
    CF_RUN(the_recorder_keeps_the_shape_it_was_asked_for);
    CF_RUN(the_recorder_keeps_the_text_input_ask);
    CF_RUN(the_recorder_keeps_the_candidate_box);
    CF_RUN(the_recorder_answers_a_wait_without_sleeping);

    cf_arena_free(&store);
    return CF_REPORT();
}
