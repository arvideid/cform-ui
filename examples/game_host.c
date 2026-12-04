/*
 * The host that already has a renderer, run as a program. It draws a scene of its own, asks the
 * framework for a page over it, uploads a sprite the page shows, and then hands the sprite back -
 * and what it prints is what the host saw of its own bytes, which is the part a window would have
 * to be opened and looked at to check. Nothing here needs a display: the reference renderer writes
 * memory, and memory is readable.
 *
 * The page is a panel over the top-left of the output rather than the whole of it, because that is
 * what a HUD is. The scene under the rest of the frame is the host's own work, untouched, and the
 * last line proves it: a pixel outside the damage reads the gradient it was drawn with.
 */
#include "game_host.h"

/* The interval a turn reports. A real host measures the gap between frames; a script states the one
 * it wants the page to move by. */
#define SCRIPT_SECONDS (1.0f / 60.0f)

static void report(const game_host *host, const char *turned) {
    printf("%-18s submits=%u builds=%u presents=%u commands=%u inked=%u held=%u tints=%u\n", turned,
           host->submits, host->builds, host->presents, host->commands, host->inked,
           host->layer.held, host->tints);
}

/* A digest over the host's own target, so a change that moves a pixel anywhere shows up as a
 * different number and a change that moves none does not. */
static uint32_t digest(const game_host *host) {
    uint32_t hash = 2166136261u;

    for (size_t at = 0u; at < sizeof host->scene; ++at) {
        hash = (hash ^ host->scene[at]) * 16777619u;
    }

    return hash;
}

static void show(const game_host *host, const char *what, uint32_t x, uint32_t y) {
    const uint8_t *pixel = game_host_pixel(host, x, y);

    printf("%-18s %s at %u,%u = rgba %3u %3u %3u %3u\n", "", what, x, y, pixel[0], pixel[1],
           pixel[2], pixel[3]);
}

int main(void) {
    game_host host;

    if (!game_host_open(&host, (cf_size){GAME_WIDTH, GAME_HEIGHT})) {
        printf("game host: the context could not start\n");

        return 1;
    }

    if (host.layer.pixels == NULL) {
        printf("game host: the renderer took no frame\n");
        game_host_close(&host);

        return 1;
    }

    /* The sprite, once. A page that uploaded on every frame would be a page that leaked on every
     * frame, and the held count is how a person sees the difference. */
    const uint32_t sprite = game_host_upload(&host, 48.0f, 48.0f);

    printf("upload             id=%u held=%u\n", sprite, host.layer.held);

    game_host_frame(&host, SCRIPT_SECONDS);
    report(&host, "first frame");
    /* Four pixels, four different answers, and each one says who drew it: the panel's own fill, the
     * texel the image box samples at that point, the scene inside the damage box where the layer is
     * transparent, and the scene outside the damage box entirely. */
    show(&host, "the panel", 8u, 8u);
    show(&host, "the sprite", 24u, 70u);
    show(&host, "the gap", 8u, 62u);
    show(&host, "the scene", GAME_WIDTH - 4u, GAME_HEIGHT - 4u);
    printf("digest             scene=%08x\n", digest(&host));

    /* Two turns with nothing happening cost no build and no submit: the host's own idle rule, run
     * over the same three questions the shell asks. */
    const uint32_t submitted = host.submits;
    const uint32_t tinted = host.tints;

    game_host_frame(&host, SCRIPT_SECONDS);
    game_host_frame(&host, SCRIPT_SECONDS);

    printf("idle turns         submits=%u (was %u), host steps=%u (was %u), presents=%u\n",
           host.submits, submitted, host.tints, tinted, host.presents);

    /* The press. The panel says how many frames the host has drawn, and the bytes under the label
     * move with it - which is the page changing the host's target rather than the host's scene
     * changing the page. */
    game_host_click(&host, "count");
    game_host_frame(&host, SCRIPT_SECONDS);
    report(&host, "after the click");
    printf("said               \"%s\" presses=%u\n", host.said, host.presses);

    /* The release. The image box stays where it is and draws nothing at all, so the panel's own
     * fill is what reads back at the texel's point and the host's held count drops to zero. */
    game_host_release(&host);
    game_host_frame(&host, SCRIPT_SECONDS);
    report(&host, "after the release");
    show(&host, "where the sprite was", 24u, 70u);
    printf("idle               held=%u texture=%u released=%u\n", host.layer.held, host.art.texture,
           host.releases);

    /* The teardown: the renderer's bytes go back, and a host that keeps drawing after it costs
     * nothing and changes nothing. */
    const uint32_t before = digest(&host);

    game_host_close(&host);

    printf("closed             pixels=%s digest kept=%s\n",
           host.layer.pixels == NULL ? "handed back" : "still held",
           before == digest(&host) ? "yes" : "no");

    /* The way out. The sprite was uploaded and given back, the frame's bytes were handed back with
     * it, and the button the script pressed answered once - which is what the exit code is for: a
     * person running this reads the lines, and ctest reads whether they added up. */
    const bool clean = sprite != 0u && host.layer.held == 0u && host.layer.pixels == NULL;

    return clean && host.presses == 1u ? 0 : 1;
}
