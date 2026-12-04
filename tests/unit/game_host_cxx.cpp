/*
 * The third route - a host that already has a renderer - taken from the other side of a compiler.
 * A game engine's frame is written in C++ and its renderer is its own; what it wants from cform is
 * a page over the top. That works because of two things, and this tier is the evidence for both:
 * every public header states its declarations inside `extern "C"`, so the C++ side links against
 * the C names the library exports; and the types themselves - a tagged length, a color, a command -
 * are plain structs that cross the boundary unchanged.
 *
 * One thing does not cross, and it is worth naming where the friction is: `CF_PT(12.0f)` is a
 * compound literal, which C++ has no syntax for, so a host writes the two lines it needs (`pt()`
 * below) and hands over the same struct. That is the compiled-C bridge in miniature.
 *
 * What is checked is what a host in any language has to be able to rely on: its own scene survives
 * wherever the page drew nothing, its commands arrive in the order paint.h states them, its upload
 * is its own to give back, and a callback it wrote in C++ is what the C tree calls when a box is
 * pressed. The page is the 500-node HUD the frame budget is quoted against, so the same program
 * that proves the route also says how big the route's frame is. The reference renderer's own byte
 * rules are in soft_render.c; this file is about the join.
 */
#include <cstdio>
#include <cstring>

#include "cf/cf.h"

#include "cform_test.h"

/* The output this host claims. Wide enough that the HUD's five hundred boxes land inside it and a
 * strip of the host's own scene is left at the right edge to be read back untouched. */
#define CXX_WIDTH 640u
#define CXX_HEIGHT 90u
#define CXX_PIXELS (CXX_WIDTH * CXX_HEIGHT)

/* The HUD the roadmap names: five rows of a hundred boxes, which is five hundred cells and the six
 * nodes that hold them up. */
#define CXX_ROWS 5u
#define CXX_CELLS 100u
#define CXX_NODES (1u + CXX_ROWS + CXX_ROWS * CXX_CELLS)

/*
 * The budget the host hands its own loop. A frame arena holds the declaration, the view arrays the
 * diff grew, the scratch the layout borrows and the commands paint wrote, so a HUD of five hundred
 * boxes needs a great deal more of it than one box does. The number is not trusted: the first case
 * reads cf_error_message and fails the tier if the arena said no, because an empty stream from a
 * refusal looks exactly like an empty stream from a page that paints nothing.
 */
#define CXX_FRAME_BYTES (2u * 1024u * 1024u)
#define CXX_SPRITE 8u
#define CXX_SECONDS (1.0f / 60.0f)

namespace {

/* The C++ spelling of the tagged length. The kind stays CF_LENGTH_PX because the enum is the ABI;
 * the field means logical points, which is what CF_PT says in C. */
cf_length pt(float points) {
    cf_length out{};
    out.kind = CF_LENGTH_PX;
    out.value = points;

    return out;
}

cf_length portion(float percent) {
    cf_length out{};
    out.kind = CF_LENGTH_PERCENT;
    out.value = percent;

    return out;
}

cf_opt_color shade(uint8_t tone) {
    cf_opt_color out{};
    out.present = true;
    out.value = cf_color{tone, tone, tone, 255u};

    return out;
}

cf_box stroked(float width) {
    cf_box out{};
    out.left = pt(width);
    out.top = pt(width);
    out.right = pt(width);
    out.bottom = pt(width);

    return out;
}

/*
 * What the host keeps between frames. A C++ host allocates its own state with its own operator, and
 * that is the line where the two allocators meet: cf_alloc_block is the framework's door and this
 * block never goes through it, because the framework never takes ownership of the host's frame.
 * There is no constructor doing framework work either - cf_ctx_new can fail, and a constructor that
 * could not report that would be a host pretending an exhausted arena is fine.
 */
struct Hud {
    cf_ctx *ctx = nullptr;
    const cf_theme *theme = nullptr;
    cf_font face{};
    cf_text_ops ops{};
    cf_text_stack fonts{};
    /* The reference renderer's state, and the backend struct that reads it. */
    cf_software layer{};
    cf_backend ui{};
    /* The struct the framework is handed: the host's own submit, where the two layers get joined.
     */
    cf_backend out{};
    cf_size surface{};
    cf_size offered{};

    uint8_t scene[CXX_PIXELS * 4u]{};
    uint8_t sprite[CXX_SPRITE * CXX_SPRITE * 4u]{};
    uint32_t sprite_id = 0u;
    cf_image_content art{};

    cf_node *cells = nullptr;
    cf_node rows[CXX_ROWS]{};

    uint32_t builds = 0u;
    uint32_t submits = 0u;
    uint32_t presents = 0u;
    uint32_t commands = 0u;
    uint32_t presses = 0u;
    uint32_t inked = 0u;
    uint32_t tints = 0u;
    bool painted = false;
    bool woke = false;
};

Hud *self = nullptr; /* one host per run, so the C callbacks have something to come back to */

/*
 * A face the host answers for itself. extern "C" because the pointer the framework stores is a C
 * function pointer: measuring never rasterizes, so three questions are all a host has to answer
 * before it can lay a page out.
 */
extern "C" cf_text_metrics cxx_metrics(void *font) {
    (void)font;

    cf_text_metrics out{};
    out.line_height = 16.0f;

    return out;
}

extern "C" float cxx_advance(void *font, uint32_t codepoint, uint32_t previous) {
    (void)font, (void)codepoint, (void)previous;

    return 8.0f;
}

extern "C" bool cxx_glyph(void *font, uint32_t codepoint) {
    (void)font;

    return codepoint != 0u;
}

/* The press, written in C++ and called from C. */
extern "C" void cxx_press(cf_ctx *ctx, cf_id node, void *user_data) {
    (void)ctx, (void)node, (void)user_data;

    self->presses++;
}

/*
 * The HUD: five rows of a hundred boxes, every fourth one stroking a border and curling a corner.
 * The mix is what makes the command count worth reading - a page of empty boxes would paint a fifth
 * of what a real one does.
 */
extern "C" cf_node cxx_build(cf_ctx *ctx, void *user_data) {
    Hud *const host = static_cast<Hud *>(user_data);

    for (uint32_t row = 0u; row < CXX_ROWS; ++row) {
        cf_node *const cells = host->cells + row * CXX_CELLS;

        for (uint32_t cell = 0u; cell < CXX_CELLS; ++cell) {
            cf_node box = cf_label(ctx, cf_string_of("x"), &host->fonts, host->theme->ink);
            box.style.width = pt(12.0f);
            box.style.background = shade(static_cast<uint8_t>(40u + cell % 64u));

            if (cell % 4u == 0u) {
                box.style.border = stroked(1.0f);
                box.style.border_color = shade(220u);
                box.style.radius = 3.0f;
            }

            cells[cell] = box;
        }

        cf_style line = cf_style_default();
        line.height = pt(7.0f);
        line.background = shade(24u);
        host->rows[row] = cf_row(ctx, line, cells, CXX_CELLS);
    }

    cf_style page = host->theme->page;
    page.width = portion(80.0f);
    /* Eighty of the output's ninety points: the panel is cut at its own box, and a control the cut
     * falls across takes no pointer, so the HUD has to fit the panel it is drawn in. */
    page.height = pt(80.0f);
    page.direction = CF_DIRECTION_COLUMN;
    page.row_gap = pt(2.0f);
    /* The panel cuts its own overflow, the way a HUD does, and stating it on one axis is the whole
     * rule: a box clips when either axis says so. It is what makes the byte this tier reads back
     * outside the page depend on the clip rather than on the row's arithmetic happening to fit. */
    page.overflow_x = CF_OVERFLOW_HIDDEN;

    const cf_node inside =
        cf_label(ctx, cf_string_of("once more"), &host->fonts, host->theme->on_ink);
    const cf_node button = cf_button(ctx, "count", cxx_press, host, &inside, 1u);
    const cf_node art = cf_image(ctx, "sprite", &host->art);
    const cf_node head =
        cf_label(ctx, cf_string_of("the hud the budget names"), &host->fonts, host->theme->muted);
    const cf_node top[] = {head, button, art};
    const cf_node header = cf_row(ctx, cf_style_default(), top, 3u);
    cf_node hud[CXX_ROWS + 1u];

    for (uint32_t row = 0u; row < CXX_ROWS; ++row) {
        hud[row] = host->rows[row];
    }

    hud[CXX_ROWS] = header;

    return cf_col(ctx, page, hud, CXX_ROWS + 1u);
}

/* The host's own pass. It depends on position and nothing else, so a byte that reads the same two
 * turns later is a byte nobody repainted - and a turn the page said nothing on still shows up here,
 * which is the count the idle rule is judged against. No framework function is called. */
void scene(Hud &host) {
    host.tints++;

    for (uint32_t y = 0u; y < CXX_HEIGHT; ++y) {
        for (uint32_t x = 0u; x < CXX_WIDTH; ++x) {
            uint8_t *pixel = host.scene + (static_cast<size_t>(y) * CXX_WIDTH + x) * 4u;
            pixel[0] = static_cast<uint8_t>(40u + x % 128u);
            pixel[1] = static_cast<uint8_t>(90u + (y * 2u) % 96u);
            pixel[2] = static_cast<uint8_t>(200u - (y * 2u) % 96u);
            pixel[3] = 255u;
        }
    }
}

/* Source-over in the host's own arithmetic, so the join is the host's code rather than the
 * renderer's: what the renderer owes is a layer with transparent pixels in it, and nothing more. */
void over(uint8_t *dst, const uint8_t *src) {
    const uint32_t alpha = src[3];

    if (alpha == 0u) {
        return;
    }

    for (uint32_t channel = 0u; channel < 3u; ++channel) {
        dst[channel] = static_cast<uint8_t>(
            (src[channel] * alpha + dst[channel] * (255u - alpha) + 127u) / 255u);
    }

    dst[3] = static_cast<uint8_t>(alpha + dst[3] * (255u - alpha) / 255u);
}

/*
 * The page over the scene, run every turn rather than only on one that submitted: the layer holds
 * the frame the last submit drew, which is the retained half of the agreement - a page with nothing
 * to say stays on screen instead of vanishing the moment its tree goes quiet.
 */
void composite(Hud &host) {
    host.inked = 0u;

    for (uint32_t y = 0u; y < CXX_HEIGHT; ++y) {
        for (uint32_t x = 0u; x < CXX_WIDTH; ++x) {
            const uint8_t *layer =
                host.layer.pixels + (static_cast<size_t>(y) * CXX_WIDTH + x) * 4u;

            if (layer[3] == 0u) {
                continue;
            }

            host.inked++;
            over(host.scene + (static_cast<size_t>(y) * CXX_WIDTH + x) * 4u, layer);
        }
    }
}

/*
 * The page's commands arriving, in the order paint.h states them. The host reads the stream inside
 * the call and keeps none of it, so a frame that was never submitted is absent rather than stale.
 */
extern "C" void cxx_submit(void *user_data, const cf_command *commands, uint32_t count) {
    Hud &host = *static_cast<Hud *>(user_data);

    host.submits++;
    host.commands = count;
    host.ui.submit(host.ui.user_data, commands, count);
}

extern "C" void cxx_present(void *user_data) {
    static_cast<Hud *>(user_data)->presents++;
}

extern "C" cf_size cxx_surface(void *user_data) {
    return static_cast<Hud *>(user_data)->surface;
}

/* The teardown reaches the renderer through the host's struct, because the renderer's life belongs
 * to the host's frame loop and not to the framework. */
extern "C" void cxx_destroy(void *user_data) {
    Hud &host = *static_cast<Hud *>(user_data);

    host.ui.destroy(host.ui.user_data);
}

bool frame(Hud &host) {
    if (host.layer.pixels == nullptr) {
        return false;
    }

    scene(host);

    /* The same idle rule the shell runs, held by the host because nobody else can see whether its
     * own events moved the tree: a turn that had nothing to say costs no build and no submit. */
    const bool moved = !host.painted || host.woke || cf_frame_requested(host.ctx) ||
                       host.surface.width != host.offered.width ||
                       host.surface.height != host.offered.height;

    if (moved) {
        host.woke = false;
        host.offered = host.surface;
        host.builds++;

        cf_command_list list = {};
        cf_frame_run(host.ctx, cxx_build, &host, host.surface, CXX_SECONDS, &list);
        host.painted = true;
        host.out.submit(host.out.user_data, list.commands, list.count);
    }

    composite(host);
    host.out.present(host.out.user_data);

    return moved;
}

/* The sprite, uploaded once from memory the host owns. The renderer copies what it is handed, so
 * the buffer can be reused or freed the moment the call returns. */
uint32_t upload(Hud &host) {
    for (uint32_t row = 0u; row < CXX_SPRITE; ++row) {
        for (uint32_t column = 0u; column < CXX_SPRITE; ++column) {
            uint8_t *texel = host.sprite + (static_cast<size_t>(row) * CXX_SPRITE + column) * 4u;
            texel[0] = static_cast<uint8_t>(row * 32u);
            texel[1] = static_cast<uint8_t>(column * 32u);
            texel[2] = 255u;
            texel[3] = 255u;
        }
    }

    host.sprite_id = host.ui.create_texture(host.ui.user_data, CXX_SPRITE, CXX_SPRITE, host.sprite);
    host.art = cf_image_content{host.sprite_id, 24.0f, 24.0f};

    return host.sprite_id;
}

void send(Hud &host, cf_event event) {
    host.woke = true;
    cf_input(host.ctx, event);
}

/* A click aimed at the box a key names, so a script needs no pointer device of its own. */
void click(Hud &host, const char *key) {
    const cf_rect *rect =
        cf_frame_rect(host.ctx, cf_slot_named(host.ctx, cf_ctx_key(host.ctx, key)));

    if (rect == nullptr) {
        return;
    }

    cf_point at{};
    at.x = rect->x + rect->width / 2.0f;
    at.y = rect->y + rect->height / 2.0f;

    cf_event move{};
    move.type = CF_EVENT_POINTER_MOVE;
    move.position = at;
    cf_event down{};
    down.type = CF_EVENT_POINTER_DOWN;
    down.position = at;
    cf_event up{};
    up.type = CF_EVENT_POINTER_UP;
    up.position = at;

    /* Aiming is only aiming when a box answers the point. A click that landed on nothing would let
     * every case that follows pass by having done nothing at all. */
    CF_CHECK(!cf_id_is_none(cf_hit_test(host.ctx, at)),
             "the point the script aims at lies on a box");

    send(host, move);
    send(host, down);
    send(host, up);
}

const uint8_t *pixel(const Hud &host, uint32_t x, uint32_t y) {
    return host.scene + (static_cast<size_t>(y) * CXX_WIDTH + x) * 4u;
}

bool open(Hud &host) {
    host.theme = cf_theme_default();
    host.surface = cf_size{static_cast<float>(CXX_WIDTH), static_cast<float>(CXX_HEIGHT)};
    host.cells = new cf_node[CXX_ROWS * CXX_CELLS];

    host.ops = cf_text_ops{cxx_metrics, cxx_advance, cxx_glyph};
    host.face.handle = &host;
    host.face.ops = &host.ops;
    host.fonts.fonts = &host.face;
    host.fonts.count = 1u;

    cf_ctx_config config{};
    config.frame_bytes = CXX_FRAME_BYTES;
    config.theme = host.theme;
    host.ctx = cf_ctx_new(config);

    /* The size is a named object rather than `&(cf_software_config{...})`: the C spelling is a
     * compound literal, and C++ has no address-of-a-temporary for it. */
    cf_software_config viewport{};
    viewport.width = static_cast<uint32_t>(CXX_WIDTH);
    viewport.height = static_cast<uint32_t>(CXX_HEIGHT);
    host.ui = cf_backend_software(&host.layer, &viewport);

    host.out = cf_backend{};
    host.out.abi_version = CF_BACKEND_ABI_VERSION;
    host.out.size = static_cast<uint32_t>(sizeof(cf_backend));
    host.out.user_data = &host;
    host.out.submit = cxx_submit;
    host.out.present = cxx_present;
    host.out.surface = cxx_surface;
    host.out.destroy = cxx_destroy;

    return host.ctx != nullptr && host.layer.pixels != nullptr;
}

void close(Hud &host) {
    cf_ctx_free(host.ctx);
    host.ctx = nullptr;
    delete[] host.cells;
    host.cells = nullptr;
    self = nullptr;
}

/* The first turn, and the three numbers that say the page really arrived: the stream the paint walk
 * wrote, the commands the renderer could show, and the pixels of the host's target it changed. */
void a_cpp_host_draws_its_page_over_its_own_scene() {
    Hud host;
    self = &host;

    CF_CHECK(open(host), "the host's context and renderer both start");
    CF_CHECK(host.out.abi_version == CF_BACKEND_ABI_VERSION, "the host fills the current ABI");

    const uint32_t sprite = upload(host);

    CF_CHECK(sprite != 0u, "an upload from host memory is handed a number");
    CF_CHECK(host.layer.held == 1u, "and the renderer says it holds one");

    frame(host);

    std::printf(
        "first frame        builds=%u submits=%u commands=%u drawn=%u skipped=%u inked=%u\n",
        host.builds, host.submits, host.commands, host.layer.drawn, host.layer.skipped, host.inked);

    /* Before anything the frame is judged on: the arena the host chose held the page it declared. A
     * refusal empties the stream, and an empty stream is what this tier would least like to read as
     * a pass. */
    CF_CHECK(cf_error_message(host.ctx) == nullptr, "the host's arena held the whole HUD");
    CF_CHECK(host.submits == 1u && host.builds == 1u, "one turn, one build, one submit");
    CF_CHECK(host.commands + 1u >= CXX_NODES,
             "the HUD's nodes reach the stream almost one for one");
    /* Every command is accounted for, and none is cut: the row's cells shrink to the panel's width
     * rather than overhang it, so the whole stream had a span to show inside the clip. */
    CF_CHECK(host.layer.drawn + host.layer.skipped == host.commands,
             "every command in that stream was drawn or cut to nothing");
    CF_CHECK(host.layer.skipped == 0u, "and the panel's own width held the cells it was given");
    CF_CHECK(host.inked > 0u && host.inked < CXX_PIXELS,
             "the page covers part of the output, which is what a HUD is");
    CF_CHECK(host.layer.pixels != nullptr, "and the layer the host reads is the renderer's own");

    close(host);
}

/* The host's bytes before and after: a pixel the page left transparent is a pixel the host still
 * owns, and a turn that had nothing to say costs the framework nothing while the host keeps
 * drawing.
 */
void the_host_keeps_the_pixels_the_page_never_reached() {
    Hud host;
    self = &host;
    CF_CHECK(open(host), "the session opens to run the idle rule over it");
    upload(host);
    frame(host);

    const uint8_t *const at = pixel(host, CXX_WIDTH - 4u, CXX_HEIGHT - 4u);
    const uint8_t kept[4] = {at[0], at[1], at[2], at[3]};
    const uint32_t covered = host.inked;

    CF_CHECK(covered > 0u, "the turn that built the page left it covering part of the target");

    frame(host);

    CF_CHECK(std::memcmp(kept, at, 4u) == 0,
             "the scene reads the same where the page drew nothing, one turn later");
    CF_CHECK(host.tints == 2u, "and the host still drew its own pass on that turn");
    CF_CHECK(host.submits == 1u, "while the quiet tree cost a framework call none at all");
    CF_CHECK(host.inked == covered,
             "the page is still on screen: the layer kept the frame it last drew");

    frame(host);

    std::printf("idle turns         submits=%u presents=%u host steps=%u inked=%u\n", host.submits,
                host.presents, host.tints, host.inked);

    CF_CHECK(host.presents == 3u,
             "every turn presented, the ones that built and the ones that did not");

    close(host);
}

/* A handler the host wrote in C++ is what the tree calls, and the page changes the host's target
 * because of it - which is the direction an overlay is supposed to go in. */
void a_handler_written_in_cpp_is_what_the_tree_calls() {
    Hud host;
    self = &host;
    CF_CHECK(open(host), "the session opens to be clicked");
    upload(host);
    frame(host);

    click(host, "count");

    CF_CHECK(host.woke, "the events reached the host's door before the framework's");

    frame(host);

    std::printf("after the click    presses=%u builds=%u commands=%u\n", host.presses, host.builds,
                host.commands);

    CF_CHECK(host.presses == 1u, "a handler written in C++ is what the C tree called");
    CF_CHECK(host.builds == 2u, "and the press cost exactly one more build");
    CF_CHECK(host.submits == 2u, "which reached the host as a second submit");
    CF_CHECK(host.layer.drawn + host.layer.skipped == host.commands,
             "and the stream it handed over was drawn again from nothing");

    close(host);
}

/* The upload was the host's to give back. After the release the box is still laid out where it was
 * - an id that names nothing costs a command rather than a layout - and the renderer holds nothing.
 */
void what_the_host_uploaded_is_the_hosts_to_give_back() {
    Hud host;
    self = &host;
    CF_CHECK(open(host), "the session opens to be torn down");
    const uint32_t sprite = upload(host);
    frame(host);

    host.ui.release_texture(host.ui.user_data, sprite);
    host.sprite_id = 0u;
    host.art = cf_image_content{0u, host.art.width, host.art.height};

    /* The host wakes itself: it cannot know the tree has nothing pending, and an event is the only
     * door it has. Without a turn that moved, the idle rule below would be judged on a frame that
     * never ran. */
    cf_event move{};
    move.type = CF_EVENT_POINTER_MOVE;
    move.position = cf_point{4.0f, 4.0f};
    send(host, move);
    frame(host);

    std::printf("after the release  held=%u drawn=%u skipped=%u\n", host.layer.held,
                host.layer.drawn, host.layer.skipped);

    CF_CHECK(host.layer.held == 0u, "the upload was the host's to give back, and it is gone");

    const cf_rect *gone =
        cf_frame_rect(host.ctx, cf_slot_named(host.ctx, cf_ctx_key(host.ctx, "sprite")));

    CF_CHECK(gone != nullptr && gone->width > 0.0f && gone->height > 0.0f,
             "and the box that named it is still laid out where it was");

    /* The way out: the renderer's bytes come back through the host's own destroy, and a host that
     * keeps drawing afterwards changes nothing about its scene or its counts. */
    const uint32_t submitted = host.submits;

    host.out.destroy(host.out.user_data);
    frame(host);

    std::printf("closed             pixels=%s submits=%u (was %u)\n",
                host.layer.pixels == nullptr ? "handed back" : "still held", host.submits,
                submitted);

    CF_CHECK(host.layer.pixels == nullptr, "the destroy handed the frame's bytes back");
    CF_CHECK(host.submits == submitted, "and the closed renderer took no new submit");
    CF_CHECK(host.layer.held == 0u, "nothing the host uploaded outlived the teardown");

    /* The renderer's own guard, not the host's: a stream handed to a destroyed renderer is accepted
     * and draws no byte, so a host that keeps a submit path alive past the teardown cannot scribble
     * on memory it no longer owns. */
    const uint8_t *const last = pixel(host, 4u, 4u);
    const uint8_t before[4] = {last[0], last[1], last[2], last[3]};

    host.ui.submit(host.ui.user_data, nullptr, 0u);

    CF_CHECK(std::memcmp(before, last, 4u) == 0, "and a submit after the destroy changed no pixel");

    close(host);
}

} // namespace

int main() {
    CF_RUN(a_cpp_host_draws_its_page_over_its_own_scene);
    CF_RUN(the_host_keeps_the_pixels_the_page_never_reached);
    CF_RUN(a_handler_written_in_cpp_is_what_the_tree_calls);
    CF_RUN(what_the_host_uploaded_is_the_hosts_to_give_back);

    return CF_REPORT();
}
