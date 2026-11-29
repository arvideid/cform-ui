/*
 * Writing a backend: the agreement between this library and a device.
 *
 * An ABI is the agreement between two pieces of code that were compiled
 * separately - which functions exist, what their arguments mean, and which
 * revision of that agreement each side was built against. Everything a page
 * above this one knows about screens arrives through the struct below, so this
 * is the file a porter reads while writing code and the one place the command
 * stream's meaning is stated in words rather than in a header comment.
 *
 * The struct is transcribed from `include/cf/backend.h`, which stays the truth:
 * `tools/check_docs.py` counts the slots in that header and refuses a sentence
 * here that names a different number, and `tools/check_api.py` refuses an ABI
 * move this page does not describe. Neither is a style preference. A porter who
 * is told the wrong count builds a struct that draws *wrong* rather than one
 * that fails.
 */
#include "pages.h"

/* The struct, in the order the header declares it. */
static const char *const shape[] = {
    "typedef struct cf_backend {",
    "    uint32_t abi_version;   /* must equal CF_BACKEND_ABI_VERSION */",
    "    uint32_t size;          /* must equal sizeof(cf_backend) as you compile it */",
    "    void *user_data;        /* your state; the engine never reads it */",
    "    void (*submit)(void *user_data, const cf_command *commands, uint32_t count);",
    "    void (*present)(void *user_data);",
    "    uint32_t (*create_texture)(void *user_data, uint32_t width, uint32_t height,",
    "                              const void *pixels);",
    "    bool (*poll_event)(void *user_data, cf_event *out);",
    "    cf_size (*surface)(void *user_data);",
    "    bool (*load_image)(void *user_data, const char *path, cf_image_content *out);",
    "    void (*release_texture)(void *user_data, uint32_t texture);",
    "    void (*destroy)(void *user_data);",
    "    void (*set_cursor)(void *user_data, cf_cursor cursor);",
    "    void (*set_text_input)(void *user_data, bool enabled);",
    "    void (*set_candidate_rect)(void *user_data, cf_rect rect);",
    "} cf_backend;",
};

/* One row per release: the library, the number it shipped on, what the struct
 * gained. The word "ABI" is deliberately not printed beside a stale number - the
 * drift check reads every such claim as a claim about the current one. */
static const char *const history[] = {
    "release   number   what the tail of the struct gained",
    " 0.1.0       10     set_cursor - the shape the pointer wears",
    " 0.2.0       11     set_text_input - asking a device for a keyboard",
    " 0.2.0       12     set_candidate_rect - where an input method stands",
};

static const char *const slots[] = {
    "submit",     "present",        "create_texture",     "poll_event",
    "surface",    "load_image",     "release_texture",    "destroy",
    "set_cursor", "set_text_input", "set_candidate_rect",
};

static const char *const jobs[] = {
    "Take this frame's shapes, in the order to draw them. The only slot nothing works "
    "without: cf_app_run does nothing at all when it is NULL.",
    "Push what the last submit drew onto the screen. Required, and it may collect your "
    "platform's input but must not empty the queue - a click that lands during a frame "
    "has to survive to the next poll_event.",
    "Upload RGBA8888 pixels and answer an id a shape can name. NULL is allowed and means "
    "image shapes draw nothing. Refuse a bad ask with 0: a zero side, absent pixels, a "
    "size no device could carry. cf_backend_sdl caps a side at 16384.",
    "Copy one waiting input event into out and say whether there was one. NULL leaves a "
    "page that draws and answers nothing.",
    "How big the output is, in logical points. NULL lays the page out against no space. "
    "There is no resize callback: the engine asks again every frame, so a new window size "
    "becomes a new layout on its own.",
    "Decode a file, upload it through the same path you take for pixels, answer the "
    "texture and the extent in points. Answer false for a file you cannot read and leave "
    "*out alone. NULL is normal - the app uploads its own bytes.",
    "Hand back the bytes behind an id the page stopped showing. The host calls it, and a "
    "backend that keeps every upload says so by leaving it NULL.",
    "Free the backend's own state: the uploads still held, the window, the bytes beside "
    "them. The host calls it once the shell has returned, last-opened first - a window "
    "that outlives its renderer is a use-after-free the other way round.",
    "Show the pointer shape the frame named, or refuse it and keep the one you have. "
    "NULL means the page keeps whatever shape the desk already had.",
    "Open or shut the device's written-text service: a screen keyboard, an input method. "
    "The words arrive as CF_EVENT_TEXT either way, so NULL costs the user a way to type "
    "on a touch device and nothing on a keyboard.",
    "Move the input method's answer box beside the run being decided. A rect of no extent "
    "means the page stopped deciding - clear what you had asked the platform to hold.",
};

/* The four command kinds, and the fields each one reads. */
static const char *const kinds[] = {
    "CF_COMMAND_FILL",
    "CF_COMMAND_BORDER",
    "CF_COMMAND_TEXT",
    "CF_COMMAND_IMAGE",
};

static const char *const fields[] = {
    "rect, clip, color, radius",
    "rect, clip, color, radius, widths - one per side, drawn inside rect",
    "rect - one run of a line, clip, text, font, color, ellipsis",
    "rect, clip, texture",
};

/* The order that gets something on screen soonest, and the traps in each step that
 * a porter only meets once the window is open. */
static const char *const steps[] = {
    " 1  fill the struct, set abi_version and size, keep your state in user_data",
    " 2  submit: clear, walk front to back, map each kind onto your fill, stroke,",
    "    glyph-run or textured-quad call, scaled by pixel density, each one under the",
    "    scissor its clip names",
    " 3  present: your device's swap, and no input collection here. It can be asked",
    "    with no submit since the last one - an idle loop shows the frame it already",
    "    drew - so a device that cannot swap twice in a row counts its own submits",
    " 4  surface: the size, in points",
    " 5  poll_event: translate input, swallow what has no cf_event meaning",
    " 6  create_texture, when you want images: 0 on a failed upload, logged once",
    " 7  load_image: decode into pixels, upload through the same path, answer the",
    "    extent in points. cf_backend_sdl reads BMP because SDL already does, and a",
    "    port with a wider decoder is why the slot exists",
    " 8  release_texture, once your device can hand bytes back: destroy what the id",
    "    named and mark the slot free, so the number can be issued again. Then",
    "    destroy, which takes down every upload still held, the window and your own",
    "    state. Both are the host's to call, so a program uploads before the loop and",
    "    releases after it - examples/gallery.c is the pattern",
    " 9  set_cursor, set_text_input, set_candidate_rect: show the shape the page named",
    "    or refuse it, open the written-text service or shut it, stand the answer box",
    "    beside the run or take it away. Leave any one out on an output that has",
    "    nothing to show, and expect the shell to ask only when the answer moves",
    "10  a font constructor whose table measures and whose handle your submit can draw",
    "11  a CMake target beside cf_backend_sdl, behind its own option, linking cf_paint",
    "    cf_text and your device library",
};

cf_node site_page_backend(cf_ctx *ctx, const site_view *view) {
    const cf_node boundary = site_section(
        ctx, view, "What crosses the boundary", "boundary",
        (cf_node[]){
            site_p(ctx, view,
                   "cf/backend.h is the only place the engine touches a window, a GPU, a "
                   "font file or a mouse. It is one struct of eleven function pointers, and "
                   "nothing else crosses in either direction - which is how the same engine "
                   "runs headless in tests and in a browser. Seven are the engine's to call: "
                   "submit, present, poll_event, surface, set_cursor, set_text_input and "
                   "set_candidate_rect. Four belong to the host: the two uploads, the release "
                   "and the teardown, which a backend fills in but never waits to be asked "
                   "for."),
            site_panel(ctx, view, shape, SITE_COUNT(shape)),
            site_note(ctx, view,
                      "There is no error code to return and no callback from the engine into "
                      "your code beyond the seven it calls. A backend that cannot open its "
                      "window returns a struct whose functions do nothing and logs the reason "
                      "once on CF_LOG_BACKEND."),
        },
        3u);

    const cf_node numbers = site_section(
        ctx, view, "The two numbers at the front", "two-numbers",
        (cf_node[]){
            site_p(ctx, view,
                   "A stream read with the wrong struct layout draws wrong rather than "
                   "failing, so both numbers are checked before the first frame and the run "
                   "idles if either disagrees. abi_version is the revision you were built "
                   "against and size is how big the struct was where you compiled. Either one "
                   "is enough to fail, and they catch different mistakes: a porter can copy a "
                   "number and get the layout wrong, and a library can be the layout you "
                   "expect with a number you never saw. A program calling cf_frame_run itself "
                   "makes that comparison by hand."),
            site_p(ctx, view,
                   "A capability is advertised by the function that would provide it: you "
                   "test the pointer, and NULL means this backend does not offer that service. "
                   "That is why only submit and present have to be filled. A separate table of "
                   "bits saying the same thing would be a second answer to keep in agreement, "
                   "so there isn't one yet - bits earn their place when one call has to speak "
                   "for several services at once."),
        },
        2u);

    const cf_node table =
        site_section(ctx, view, "The eleven, and what each one owes", "the-eleven",
                     (cf_node[]){
                         site_pairs(ctx, view, slots, jobs, SITE_COUNT(slots), TERM_WIDTH),
                     },
                     1u);

    const cf_node loans = site_section(
        ctx, view, "On loan, or yours", "lifetimes",
        (cf_node[]){
            site_p(ctx, view,
                   "The shape list is on loan for the duration of submit only. It lives in "
                   "memory the frame owns and is recycled before the next frame, so a backend "
                   "that draws later - deferred, a display list, a recorder - copies what it "
                   "needs into memory it owns. cf_command.text.chars is on loan the same way "
                   "and is not zero-terminated; text.length is how far it goes. "
                   "cf_command.font outlives every frame: fonts belong to the theme, never "
                   "free one."),
            site_p(ctx, view,
                   "An id from create_texture is yours until release_texture takes it back, "
                   "and zero means there is no texture - a drawable answer, not an error. A "
                   "retired id may be handed out again by the next upload, which is what the "
                   "slot is for, and that is exactly why a shape naming a retired id has to "
                   "draw nothing rather than whatever the number has come to mean. Release "
                   "only what no frame can still name: a backend that defers its drawing keeps "
                   "the textures that stream named until it has drawn them."),
            site_aside(ctx, view,
                       "user_data is never read by the engine. It is yours, and every one of "
                       "the eleven takes it first so all of your state hangs off one pointer."),
        },
        3u);

    const cf_node points = site_section(
        ctx, view, "Points, never pixels", "points",
        (cf_node[]){
            site_p(ctx, view,
                   "surface, cf_event.position and cf_command.rect are all in logical points. "
                   "The device pixel ratio is your private business - the SDL backend reads it "
                   "per submit and multiplies. No layer above this boundary has ever seen a "
                   "pixel, so a port that passes pixel sizes upward has leaked the device into "
                   "the layout."),
        },
        1u);

    const cf_node stream = site_section(
        ctx, view, "The shape list", "commands",
        (cf_node[]){
            site_p(ctx, view,
                   "Four kinds, appended in paint order: a parent before its children, a "
                   "border after the fill it surrounds. Clear the surface, walk the array "
                   "front to back, and that is the entire compositing rule. A radius larger "
                   "than half the shorter side means a half-circle and the sender intends "
                   "that, so don't clamp it away; a side with no widths entry draws nothing."),
            site_pairs(ctx, view, kinds, fields, SITE_COUNT(kinds), TERM_WIDTH),
            site_p(ctx, view,
                   "Text arrives already broken and measured, one command per run of a line - "
                   "the stretch one font draws. A line whose stack fell back part-way is "
                   "therefore several commands: set each at its own rect.x and the word comes "
                   "out as wide as the layout charged for it, because the advances in the "
                   "stream are the advances the measure paid. Don't re-wrap or re-measure, or "
                   "you draw lines the layout never made room for. When ellipsis is set the "
                   "bytes stop short and you append U+2026, and the width already includes it."),
            site_note(ctx, view,
                      "clip is the part that trips people up. A shape that sticks out of a "
                      "scrolling box keeps its full size, because cf_paint only drops shapes "
                      "that miss the viewport entirely: what cuts it is clip, the nearest box "
                      "that hides its overflow. A sharp fill arrives already cut to clip, "
                      "because cutting a plain rectangle is free. A rounded fill, an image, a "
                      "border and a text line cannot be cut - shrinking the rect would move "
                      "the corner a radius rounds, remap the UVs, shift the stroke or lift the "
                      "baseline - so all four keep their true rect and you must scissor to "
                      "clip. A clip of no extent means the whole output."),
        },
        4u);

    const cf_node input = site_section(
        ctx, view, "Input coming back", "input",
        (cf_node[]){
            site_p(ctx, view,
                   "poll_event hands over one event per call and returns false when none are "
                   "left, so the engine drains the queue every frame and nothing piles up "
                   "while a window sits idle. Map your device's input onto cf_event_type and "
                   "nothing else. CF_EVENT_QUIT closes the loop and never reaches the tree; "
                   "the other way a run ends comes from inside the page, through "
                   "cf_request_quit. The engine takes F12 for its own inspector before your "
                   "page sees it."),
            site_p(ctx, view,
                   "A key event carries one of the cf_key numbers, not your platform's: map "
                   "backspace, enter, the four arrows, home, end, delete, escape, tab, the "
                   "space bar and F12. A key you have no word for keeps its own number, which "
                   "no widget reads, and a key that types a character types it through "
                   "CF_EVENT_TEXT - so letters never need mapping. cf_event.mods carries the "
                   "bits held when the key went down, which is how a field learns that shift "
                   "meant extend the selection rather than type a capital; report zero if you "
                   "would rather not track it."),
            site_p(ctx, view,
                   "A pointer that went away without letting go - the window lost it, a touch "
                   "slid off the surface - is a CF_EVENT_POINTER_CANCEL rather than an up. It "
                   "ends the press and the capture that press booked and clicks nothing, "
                   "because a pointer that vanished cannot have come up inside a box. A port "
                   "that reports nothing leaves the page holding a press no hand is making."),
        },
        3u);

    const cf_node asks = site_section(
        ctx, view, "The three device asks", "device-asks",
        (cf_node[]){
            site_p(ctx, view,
                   "set_cursor, set_text_input and set_candidate_rect answer what the frame "
                   "knows rather than what it draws: cf_frame_cursor names the shape the hand "
                   "is over, cf_frame_takes_text says whether the box holding the keyboard "
                   "takes written text, and cf_frame_composition_rect says where the run an "
                   "input method is deciding stands. cf_app_run puts each answer on the "
                   "matching slot."),
            site_p(ctx, view,
                   "Three things every port can rely on. Only a moved answer arrives: the "
                   "shell remembers what it last handed over and asks again when the frame "
                   "disagrees, so a page at rest costs no platform call per frame. NULL is a "
                   "normal backend: an offscreen target, a recorder and a device with no "
                   "pointer leave the slot out and the page loses the gesture, not the "
                   "picture. A refused ask is not an error - keep showing what you have and "
                   "say nothing, since this is the one place where logging would be a line "
                   "per hover."),
            site_aside(ctx, view,
                       "The candidate box is the run, not the caret: its width is what the "
                       "laid line measured for the bytes the method handed over, so it is "
                       "drawn from the same numbers as the page's own underline. A backend "
                       "that wants a caret uses its bottom-left corner and adds the window's "
                       "origin, because the frame knows only its page."),
        },
        3u);

    const cf_node things = site_section(
        ctx, view, "Fonts, images and the clipboard", "fonts",
        (cf_node[]){
            site_p(ctx, view,
                   "cf_font is a handle plus a table of functions that answers measuring "
                   "only: metrics, advance, has_glyph. It never draws a glyph - that is the "
                   "other half of the same object, reached from the font on each text command. "
                   "cf_command.font.handle is whatever your own constructor made, so a port "
                   "pairs the two: cf_font_sdl goes with cf_backend_sdl. A font is the host's "
                   "and the constructor has a pair; nothing in the framework closes one. Close "
                   "fonts before you call destroy, because the teardown may be the thing that "
                   "stops the platform they sit on."),
            site_p(ctx, view,
                   "Copy, cut and paste are not a cf_backend slot. A widget reaches a "
                   "cf_clipboard the host owns and names in its cf_app_config, because a "
                   "drawing backend and a clipboard have nothing to say to each other: a shell "
                   "that draws into one window may be asked to put bytes somewhere else. read "
                   "copies what fits and answers a cf_string pointing into the caller's "
                   "buffer - asked with no buffer it answers the length alone - and bytes past "
                   "the capacity drop at the edge of a scalar rather than mid-sequence. write "
                   "is handed borrowed bytes and answers whether they were kept. A refusal is "
                   "the ordinary answer and nothing reports it; a port with nowhere to put "
                   "bytes leaves the pair out."),
        },
        2u);

    const cf_node lost = site_section(
        ctx, view, "When the output goes away", "lost-device",
        (cf_node[]){
            site_p(ctx, view,
                   "A reset driver, a removed adapter and a window the desktop closed under "
                   "you all look the same from the draw path: the frame you made is not on "
                   "screen and the next one will not be either. The contract does not ask a "
                   "backend to win the device back - the device belongs to the host - but it "
                   "does ask three things: say it once on CF_LOG_BACKEND rather than once per "
                   "shape, draw nothing after it, and keep answering release_texture and "
                   "destroy so a host can finish its teardown. Recovery is the host's: destroy "
                   "the backend, open a new one, upload again."),
            site_aside(ctx, view,
                       "cf_backend_sdl takes a refused SDL_RenderPresent as that signal: it "
                       "stops drawing, answers 0 to an upload, and lets the release and the "
                       "teardown run. A loss that shows up only as a failed draw and never a "
                       "failed present is not detected - no test here can make SDL refuse a "
                       "frame, so that half stays a desktop case for a person and a window."),
        },
        2u);

    const cf_node order = site_section(
        ctx, view, "Porting, in order", "porting",
        (cf_node[]){
            site_p(ctx, view,
                   "The order is the one that gets something on screen soonest: draw before "
                   "you upload, and upload before you ask the device for anything on the "
                   "user's behalf."),
            site_panel(ctx, view, steps, SITE_COUNT(steps)),
        },
        2u);

    const cf_node numbers_axe = site_section(
        ctx, view, "The backend ABI is a second axis", "abi-number",
        (cf_node[]){
            site_p(ctx, view,
                   "CF_BACKEND_ABI_VERSION is 12. It moves when the cf_backend struct moves "
                   "or the command and event layouts move - the things a compiled driver and "
                   "the engine must agree on byte for byte. It does not move when a function "
                   "is added to cf_widget.h, and it is not a re-encoding of the library "
                   "version: a caller of the library reads one number and whoever writes a "
                   "driver reads both."),
            site_panel(ctx, view, history, SITE_COUNT(history)),
            site_note(ctx, view,
                      "Slots are appended at the tail and never reordered or removed, so an "
                      "older driver still finds submit where it expects it and an engine that "
                      "needs a slot the driver left NULL asks for it by checking. A change "
                      "that adds no slot needs no number of its own: a font close is one, and "
                      "so is the clipboard, which went onto the context as a host-owned pair "
                      "instead of into the struct. tools/check_api.py refuses a move this "
                      "table does not name."),
        },
        3u);

    const cf_node proof = site_section(
        ctx, view, "Proving it works", "proof",
        (cf_node[]){
            site_p(ctx, view,
                   "src/backend/headless/record.c does five of the eleven and is a legal "
                   "backend: the two a shell has to have, and the three device asks it keeps "
                   "rather than acts on. It takes no uploads and keeps no device state, so its "
                   "resource slots stay NULL. Keeping the shape, the written-text answer and "
                   "the candidate box instead of showing them is how the app tests tell a "
                   "decision the shell made from one nobody read."),
            site_p(ctx, view,
                   "Nothing in the test suite looks at a pixel, on purpose. The layers below "
                   "the backend are covered by that recorder, which keeps the last shape list "
                   "in memory it owns, and the golden tier snapshots the list as text. So a "
                   "new backend proves itself by running the demo: build with your option on, "
                   "run gallery, and look at it. The shapes you must draw are exactly the ones "
                   "the golden files already name, so a disagreement between what the recorder "
                   "saw and what your window showed is the whole bug report."),
            site_aside(ctx, view,
                       "Add a CMake target beside cf_backend_sdl, behind its own option, "
                       "linking cf_paint cf_text and your device library. Only src/backend/*/ "
                       "and src/app/ may name a platform header, and tools/check_includes.py "
                       "is what enforces it."),
        },
        3u);

    const cf_node ways_out[] = {
        site_link(ctx, view, "to-backend-h", "cf/backend.h", SITE_BLOB "include/cf/backend.h"),
        site_link(ctx, view, "to-recorder", "The recorder backend",
                  SITE_BLOB "src/backend/headless/record.c"),
        site_link(ctx, view, "to-sdl-backend", "The SDL backend",
                  SITE_BLOB "src/backend/sdl/gpu.c"),
    };

    const cf_node blocks[] = {
        boundary, numbers,
        table,    loans,
        points,   stream,
        input,    asks,
        things,   lost,
        order,    numbers_axe,
        proof,    site_strip(ctx, ways_out, SITE_COUNT(ways_out)),
    };

    return site_page(ctx, view, SITE_GROUP_DOCS, "Writing a backend", "writing-a-backend",
                     "One struct of eleven function pointers is the whole agreement between "
                     "this library and a device: what it draws, what it measures, and what it "
                     "may keep past the call.",
                     blocks, SITE_COUNT(blocks));
}
