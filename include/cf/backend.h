#ifndef CF_BACKEND_H
#define CF_BACKEND_H

#include <stdbool.h>
#include <stdint.h>

#include "cf/event.h"
#include "cf/paint.h"
#include "cf/text.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * The one boundary a renderer crosses to draw a frame. `abi_version` names the
 * stream layout the backend reads and the event struct it writes, and
 * `cf_backend.size` names how big the struct was where the backend was compiled;
 * a caller checks both before the first submit, because data the backend misreads
 * draws wrong rather than failing. A number a porter can copy and a size only the
 * compiler knows catch different mistakes, which is why the struct carries both.
 *
 * 10 added the cursor: a shape to show, which an output that has no pointer can
 * leave unanswered.
 *
 * 11 added the text-input ask: whether the page currently has a box that takes
 * written text, which a device with no keyboard to show can leave unanswered.
 *
 * 12 added the candidate box: where an input method should stand its answers while a
 * run is being decided, which a device with no input method can leave unanswered.
 *
 * 13 added the wait: how long a shell at rest may sleep before it looks again, which an
 * output that cannot sleep - a recorder, a host that owns its own waiting - leaves
 * unanswered and goes on asking poll_event every turn.
 *
 * 14 added the direction a text run travels in: `cf_command.rtl`, set on a text command whose
 * letters run to the left. A backend that shapes through a library hands the bytes over with that
 * direction and needs nothing else; one that places glyph by glyph steps from the run's right edge.
 * A backend that does neither still draws the run where the measure put it, so a driver written
 * before this number keeps working and reads the flag as it reads the fields it never saw.
 */
#define CF_BACKEND_ABI_VERSION 14u

typedef struct cf_backend {
    uint32_t abi_version;
    /* Set this to `sizeof(cf_backend)` as your translation unit sees it. Slots
     * are appended, never reordered, so a struct of the wrong size is a library
     * built against another revision of this header whatever its version number
     * says. */
    uint32_t size;
    void *user_data;
    /* Hands the frame's stream over. The commands are borrowed for the call
     * alone - a backend that draws after it returns copies them first. */
    void (*submit)(void *user_data, const cf_command *commands, uint32_t count);
    /* Shows what the last submit carried, to the output the backend owns. A
     * shell presents every turn of its loop, so a call may follow one with no
     * submit between them, and keeping the output honest then is the
     * backend's. */
    void (*present)(void *user_data);
    /* Uploads RGBA8888 pixels, one byte per channel, row after row, as a
     * texture the stream's image commands name. The buffer has to hold
     * width*height*4 bytes, and both sides have to be real: zero, absent pixels
     * and a side no display can carry are refused rather than half-uploaded.
     * Zero names a texture the backend refused: nothing was uploaded, nothing
     * will draw. */
    uint32_t (*create_texture)(void *user_data, uint32_t width, uint32_t height,
                               const void *pixels);
    /* Moves one device event into `out` and answers whether it took one.
     * The queue belongs to whoever reads it every frame; a backend without
     * input leaves this NULL and its caller runs without events. */
    bool (*poll_event)(void *user_data, cf_event *out);
    /* The output's extent in logical points, read fresh each call so a
     * resize takes without a callback. A backend without an output leaves
     * this NULL and its caller lays out against nothing. */
    cf_size (*surface)(void *user_data);
    /* Reads an image file, uploads it, and answers the texture to draw and the
     * extent it holds in logical points. The path is the platform's to open and
     * the formats the backend decodes; a file that will not open, a format it
     * cannot read or a backend with no decoder answers false and leaves `out`
     * alone. Load once and keep the answer: an upload per frame is a texture per
     * frame, and the id the answer carries is the host's to retire below. */
    bool (*load_image)(void *user_data, const char *path, cf_image_content *out);
    /*
     * Retires a texture the stream no longer needs. The id is the host's to
     * track and the backend's to forget: after the call an image command that
     * still names it draws nothing, and a later upload may be handed the same
     * number. A host therefore releases a texture only once no frame in flight
     * can name it - a backend that defers its drawing past submit keeps the
     * bytes alive until it has drawn them, so releasing earlier would draw a
     * texture the host believes it handed back. Zero, and an id retired
     * already, ask for nothing and say so.
     */
    void (*release_texture)(void *user_data, uint32_t texture);
    /*
     * Frees what the backend took for itself: the uploads, the window, the
     * bytes beside them. The host calls it once, after the shell it was handed
     * to has returned, because the shell borrows the backend and leaves the
     * host's window standing. Nothing may be submitted through a destroyed
     * backend, and a backend built as a zero struct has nothing here to call.
     */
    void (*destroy)(void *user_data);
    /*
     * Shows the pointer shape the frame asks for: the hand over a box that acts,
     * the I-beam over a field, the arrow elsewhere. The shell calls this only when
     * the answer moves, so a page at rest costs no platform call per frame, and an
     * output with no cursor to set - offscreen, a headless run, a desk that refuses
     * the shape - leaves the slot NULL and is no worse for it. The ask is "show this
     * if you can": a backend that has one shape and no more says nothing and keeps
     * the one it has.
     */
    void (*set_cursor)(void *user_data, cf_cursor cursor);
    /*
     * Opens or shuts off the device's service that turns keys into written text -
     * the screen keyboard, the input method, whatever the platform calls it. The
     * page's answer is `cf_frame_takes_text`, and the shell calls this only when the
     * answer moves, so a page the keyboard is resting on costs no platform call per
     * frame. It is the pair the platform documents as one: a device where the text
     * arrives whatever it is told, and one with nothing to show, both leave the slot
     * NULL and are no worse for it - the words a field receives come through the same
     * `CF_EVENT_TEXT` either way.
     */
    void (*set_text_input)(void *user_data, bool enabled);
    /*
     * Moves, or puts away, the box an input method stands its candidates beside: the
     * run it is deciding, in the same logical points the commands arrive in. A rect of
     * no extent is the page saying it has stopped deciding, and a backend that is
     * passed one should clear whatever it had asked the platform to hold.
     *
     * The shell calls only when the answer moves, so a page at rest costs no platform
     * call per frame. The ask rides the same door as the text-input one above and is
     * worth nothing on its own: a run a platform cannot see is still drawn by the page,
     * which paints the bytes it was handed, so a device with no input method - or one
     * that places its own window - leaves the slot NULL and is no worse for it.
     */
    void (*set_candidate_rect)(void *user_data, cf_rect rect);
    /*
     * Sleeps until an event is pending or `seconds` have passed, and answers whether an
     * event is what woke it. The caller then reads the queue through `poll_event` as
     * often as it likes: nothing is taken here, so a wait cannot lose an event to a
     * translation it does not know about.
     *
     * `seconds` is the page's ask, not a promise: a backend may wake on an event, or
     * sooner than asked when it bounds its own sleeps, and answering false then costs the
     * page one look it did not strictly need rather than a frame it missed. When the
     * caller states no ask at all - zero - the wait is the backend's own bound, short
     * enough that a lost wake costs a stutter rather than a stuck frame. A host that has
     * no way to sleep leaves this NULL and its caller keeps the turn it has always run,
     * asking poll_event and presenting again.
     */
    bool (*wait)(void *user_data, float seconds);
} cf_backend;

/*
 * An output that stops taking frames - a reset driver, a window the desktop took
 * away - leaves the backend with nothing to draw into. It then draws nothing, takes
 * no further upload, and says so once instead of once per shape, because a page
 * that keeps asking shows the screen an older frame and buries the reason. It still
 * answers `release_texture` and `destroy`: a host that cannot finish a teardown has
 * bytes it has no way to reach. Nothing across this boundary wins a device back -
 * recovery is the host closing this backend and opening another, which is why a
 * texture id never outlives the backend that made it.
 */

/*
 * The headless backend: it keeps the last submitted stream in its own arena
 * so a test reads what a device would have drawn. The store it hands back is
 * owned, so the stream survives the caller rewinding the arena the paint list
 * came out of. The zero state is an empty recorder. It takes no uploads and no
 * device state of its own, so the two resource slots stay NULL: a host that
 * releases through this backend has to ask the slot first, exactly as it does
 * for a third-party backend that reclaims nothing. It keeps the last cursor it
 * was asked to show, which is how a test tells "the shell applied the frame's
 * answer" from "someone read the frame's answer", and it keeps the last
 * text-input ask for the same reason. It keeps the last candidate box too, where a
 * zero-extent rect is the answer that says the page stopped deciding - the state the
 * recorder starts in, and the one a test reads after the run takes the field away. It
 * keeps the waits too, since a run that never slept and a run that slept a second are the
 * same page to look at and a different load to measure: `waits` counts the asks and
 * `waited` the interval of the last one. The wait itself answers false at once, because a
 * test that blocked on a clock could not say what it had run.
 */
typedef struct cf_recorder {
    cf_arena *arena;
    cf_command *commands;
    uint32_t count;
    uint32_t capacity;
    /* The shape the shell last asked this device to put under the pointer. */
    cf_cursor cursor;
    /* Whether the shell last asked this device to take written text. */
    bool text_input;
    /* Where the shell last asked this device to stand an input method's answers. */
    cf_rect candidate;
    /* How often a resting shell asked to be woken, and what it asked to wait for. */
    uint32_t waits;
    float waited;
} cf_recorder;

/* A backend that records instead of draws. A NULL recorder submits nothing. */
cf_backend cf_backend_recorder(cf_recorder *recorder);

/*
 * The software reference renderer: it turns the stream into RGBA8 bytes with no platform, no
 * driver and no clock, so a test can compare what a frame drew as data. It is a *reference*, not
 * a fast path - the whole point is that two runs of one stream agree to the byte on any machine.
 *
 * Every rule it applies is stated where it is applied and bounded to integers, because a float
 * that rounds the other way at an optimization level would make a byte comparison mean nothing:
 * a rect covers the pixels its own span reaches, cutting a rounded corner by the distance from
 * the corner's centre to a pixel's centre, a clip keeps the pixels its own span covers, and a
 * texture is sampled at a pixel's centre, in the texel whose span that centre falls in. Alpha
 * composites source-over in integer arithmetic. A frame is whatever the last submit drew, cleared
 * to transparent black where nothing was painted - it is a layer, so a host that lays it over a
 * scene of its own keeps what it drew where the page drew nothing - and an upload is copied: the
 * buffer it came from is the caller's and dies when the caller says so.
 *
 * It draws no font. A text command becomes one sign per cluster the run carries, placed across
 * the rect the measure paid for in the order the run travels, a sign's height being a whole
 * number read out of that cluster's own bytes. That is what a byte comparison then proves: that
 * the measure's runs reached the frame, in order, at the widths the measure charged for them.
 * Whether a glyph looks like its letter is SDL's to show and a person's to judge.
 *
 * The zero state is an empty renderer that draws nothing and refuses uploads, and the destroy slot
 * is what hands the bytes back - after it the pixel array is NULL, so a host that keeps drawing
 * through a destroyed backend costs nothing and shows nothing.
 */
typedef struct cf_software {
    /* The frame, RGBA8, row after row: `width` * `height` * 4 bytes the renderer owns until the
     * backend is destroyed. Transparent where the last submit drew nothing. NULL before the first
     * open and after the destroy. */
    uint8_t *pixels;
    uint32_t width;
    uint32_t height;
    /* The uploads, in the order the ids name them. Each slot is the renderer's own record, not
     * the pixels: what a host may read is the number it was handed. A retired slot is NULL and its
     * number may be handed out again, which is what makes a stale id draw nothing rather than
     * crash, and the count is how many slots the table holds - one past the largest id ever
     * issued, so a number a host is still holding never means a different texture. */
    void **textures;
    uint32_t texture_slots;
    /* What the last submit did, so a test reads the frame rather than counting its own calls:
     * commands drawn, and commands skipped for naming nothing the renderer could show. */
    uint32_t drawn;
    uint32_t skipped;
    /* How often a frame was presented, and how many uploads the renderer is holding right now - a
     * texture leaves this count when it is released and the whole set when the backend is
     * destroyed, so a host that gave everything back reads zero rather than a number to chase. */
    uint32_t presents;
    uint32_t held;
} cf_software;

typedef struct cf_software_config {
    uint32_t width;
    uint32_t height;
} cf_software_config;

/*
 * A renderer writing into `out`'s own bytes. An output of no extent, one whose side a buffer
 * cannot hold, and a frame that cannot be allocated are all refused - `out` keeps no pixels and
 * every slot answers without drawing - because a frame nobody can look at is a mistake rather
 * than a small window. `out` left NULL answers a backend that draws nothing, the same way a NULL
 * recorder records nothing.
 */
cf_backend cf_backend_software(cf_software *out, const cf_software_config *config);

/*
 * The renderer backend, built when CFORM_WITH_SDL_BACKEND is on: it opens
 * its own window, answers the shell's polls with the device's events, and
 * draws the stream through SDL's GPU-accelerated renderer. A frame is
 * whatever the last submit drew, cleared to black where nothing was painted.
 * Rects arrive in logical points; the window's pixel density is the
 * backend's to apply.
 *
 * The names below - the four SDL-shaped ones (`cf_backend_sdl`,
 * `cf_sdl_install_log_sink`, `cf_clipboard_sdl`, `cf_font_sdl`), the font close
 * and the two browser-shaped route calls - belong to the source tree. cmake
 * --install packages the headless backend by default; the SDL floor travels
 * only when CFORM_INSTALL_SDL_BACKEND=ON, and that build reads SDL3 and SDL3_ttf
 * as installed packages rather than FetchContent sources, because an exported
 * target may name only a dependency its consumer can find too. A consumer of a
 * package built that way links cform::cf_backend_sdl and says nothing about SDL;
 * a consumer of the default package either builds cform with
 * CFORM_WITH_SDL_BACKEND=ON and links cf_backend_sdl from the same tree, or
 * writes its own backend against the cf_backend struct above. The
 * declarations stay here so the examples do not need a second header; an
 * installed consumer who tries to call them finds the symbol missing at the
 * linker, not at the compiler.
 */
typedef struct cf_sdl_config {
    const char *title;
    uint32_t width;
    uint32_t height;
    /* The smallest window the drag allows, in the same logical points as the
     * start size, so a page is never asked to lay out in less room than its
     * own declarations can fit. Zero leaves the window unbounded. */
    uint32_t min_width;
    uint32_t min_height;
} cf_sdl_config;

/* A backend drawing to a new window. A window that cannot open is a backend
 * that draws nothing, reported once on CF_LOG_BACKEND. */
cf_backend cf_backend_sdl(const cf_sdl_config *config);

/*
 * Route the library's diagnostics through SDL's log channel. A host that
 * owns its sink does not call this; a host that has none and wants the
 * backend's words to reach the platform's viewer does. Installing is not
 * automatic on `cf_backend_sdl` because the backend has no way to know
 * whether the caller already put a sink in place, and overwriting a
 * game engine's debug overlay with SDL_Log is exactly what a host reaching
 * for a pluggable backend wants to avoid.
 */
void cf_sdl_install_log_sink(void);

/*
 * The desk's clipboard as the pair a field reads and writes, built when
 * CFORM_WITH_SDL_BACKEND is on. Hand it to cf_app_config.clipboard, or to a
 * context's own slot, and the page's copy, cut and paste reach the desktop; leave
 * it out and those keys move nothing. Nothing is remembered between the calls, so
 * the pair needs no closing: a page that stops using it has nothing to hand back.
 */
cf_clipboard cf_clipboard_sdl(void);

/*
 * The SDL font table over a TrueType or OpenType file, built when
 * CFORM_WITH_SDL_BACKEND is on. Measuring never rasterizes: the file is
 * read for its metrics alone, and the pen distances it answers are the ones
 * cf_text walks read. A font lives as long as its owner - the theme that
 * resolves it - does, and one that will not open measures nothing,
 * reported once on CF_LOG_BACKEND.
 */
cf_font cf_font_sdl(const char *file_path, float point_size);

/*
 * Hands back what cf_font_sdl took: the font file's metrics and the platform
 * reference the constructor held beside them. The font is the caller's, so
 * nothing above the theme asks for this; a theme that keeps a font keeps it
 * for the run. After the call the struct is the zero one, which measures and
 * draws nothing, so a page that still names it shows blanks instead of reading
 * through bytes that are no longer a font - and a second call on it is
 * nothing.
 *
 * Close the fonts before destroying the backend they were drawn with: a font
 * belongs to the platform, and the teardown may be the thing that stops it.
 */
void cf_font_sdl_close(cf_font *font);

/*
 * The route in the browser's address bar: the text after the `#`, which is what
 * lets one page served once carry a whole site and still hand out a link that
 * opens on the page a reader meant. Reading fills `out` with up to `size` bytes,
 * terminates it, and answers false when there was no route or the buffer could
 * not hold the one there was - a caller that reads false shows its first page.
 * Writing takes the route without its `#` and leaves the address bar where the
 * page the reader is on actually is.
 *
 * Both are answered by the SDL backend's link, because the browser is the
 * platform that has an address bar and it is the platform that backend is built
 * for. Everywhere else the write does nothing and the read always answers false,
 * so a page can navigate through these without a conditional of its own and a
 * host without a browser picks its page some other way.
 *
 * `cf_web_open_url` is the same seam pointed outward: a drawing has no anchor
 * element, so the only way a page can hand a reader to something that is not this
 * document is to ask the browser for a tab. Where there is no browser it does
 * nothing, which is the honest answer rather than a failure - a link that cannot
 * go anywhere is a link the host should not have shown.
 */
bool cf_web_read_hash(char *out, uint32_t size);
void cf_web_write_hash(const char *route);
void cf_web_open_url(const char *url);

/*
 * The run a reader is owed as text.
 *
 * A canvas paints words and keeps none of them, so a browser has nothing to select:
 * no highlight, no Ctrl+C, no long-press, no find-in-page. This is the seam for that.
 * The bytes go to the document's own editable box, which is then focused and wholly
 * selected, and the rest is the browser's - the copy needs no permission, because
 * writing what is already selected is not a request for anything.
 *
 * A page offers the run it wants the reader to have: a paragraph under a press, a
 * panel of code, the whole document. Whoever holds the answer to "which text" is the
 * page, since that is a question about the document and not about the platform.
 *
 * True for a run that landed in the box, false where there is no browser to hold one
 * and for nothing to offer. A host that gets false has the clipboard pair, which moves
 * the same bytes the other way round - into the desk rather than into a selection.
 */
bool cf_web_offer_text(const char *utf8);

#ifdef __cplusplus
}
#endif
#endif
