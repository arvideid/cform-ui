/*
 * The route a program with a renderer of its own takes, asserted over the header that program runs.
 * `examples/game_host.c` prints the same numbers for a person; this file decides whether they added
 * up, so the route cannot drift into something only the demo could pass.
 *
 * What the route owes and nothing above it can supply is named here one claim at a time. The page
 * lands in the host's own target and stops where its box stops. The host's pass runs every turn, so
 * a byte outside the damage is exactly the value its own gradient says - stated as a value, not as
 * a picture. A turn the tree sat through costs the framework nothing and the host its frame. An id
 * the host gives back stops drawing on the very next turn, which is the frame the host had to wake
 * itself for. And after the destroy the renderer's bytes are the host's again and no submit can
 * take them back.
 *
 * The byte rules themselves - which pixel a rect reaches, what a clip cuts, how a run is sampled -
 * are in tests/unit/soft_render.c. This file is about the join: what a host sees of the framework
 * and what the framework sees of the host.
 */
#include "game_host.h"

#include "cform_test.h"

/* A digest over the host's target, so a change anywhere in it shows up as a different number and a
 * turn that touched nothing does not. */
static uint32_t digest_of(const game_host *host) {
    uint32_t hash = 2166136261u;

    for (size_t at = 0u; at < sizeof host->scene; ++at) {
        hash = (hash ^ (uint32_t)host->scene[at]) * 16777619u;
    }

    return hash;
}

/* Does the byte at this point read what the host's own pass drew there, with nothing composited
 * over it? This is the whole claim of an overlay, and it is checkable because the host's formula is
 * one line per channel. */
static bool scene_stands(const game_host *host, uint32_t x, uint32_t y) {
    uint8_t want[4];

    game_scene_pixel(x, y, host->tints, want);

    return memcmp(game_host_pixel(host, x, y), want, sizeof want) == 0;
}

/* And the other half: the byte reads differently from the value the host's pass wrote, so something
 * from the page is what a person would see there. */
static bool scene_changed(const game_host *host, uint32_t x, uint32_t y) {
    return !scene_stands(host, x, y);
}

/* The host, opened and given a sprite. A context that refused its arena or an output that took no
 * bytes would make every claim below vacuous, so the cases start by saying it did not. */
static bool open_host(game_host *host) {
    if (!game_host_open(host, (cf_size){(float)GAME_WIDTH, (float)GAME_HEIGHT})) {
        return false;
    }

    if (host->layer.pixels == NULL || game_host_upload(host, 24.0f, 24.0f) == 0u) {
        game_host_close(host);

        return false;
    }

    return true;
}

/*
 * The first turn. The stream, the layer it became, the box the host was told to copy and the two
 * bytes at either side of that box: one the page owns, one the host still owns outright.
 */
static void the_page_lands_on_the_bytes_the_host_owns(void) {
    game_host host;

    if (!open_host(&host)) {
        CF_CHECK(false, "the host's context and renderer both start");
        return;
    }

    game_host_frame(&host, 1.0f / 60.0f);

    printf("first turn   submits=%u commands=%u drawn=%u skipped=%u inked=%u damage=%.0f,%.0f "
           "%.0fx%.0f\n",
           host.submits, host.commands, host.layer.drawn, host.layer.skipped, host.inked,
           host.damage.x, host.damage.y, host.damage.width, host.damage.height);

    CF_CHECK(host.submits == 1u && host.builds == 1u, "one turn, one build, one submit");
    CF_CHECK(host.commands > 0u, "the page had something to draw");
    CF_CHECK(host.layer.drawn == host.commands && host.layer.skipped == 0u,
             "and every command in that stream reached the output");
    CF_CHECK(host.inked > 0u && host.inked < GAME_WIDTH * GAME_HEIGHT,
             "the page owns part of the target, which is what an overlay is");
    CF_CHECK(host.damage.x >= 0.0f && host.damage.y >= 0.0f &&
                 host.damage.x + host.damage.width <= (float)GAME_WIDTH &&
                 host.damage.y + host.damage.height <= (float)GAME_HEIGHT,
             "and the box it reported lies inside the output the host named");
    CF_CHECK(scene_changed(&host, 8u, 8u), "the byte inside that box carries the page");
    CF_CHECK(scene_stands(&host, GAME_WIDTH - 2u, GAME_HEIGHT - 2u),
             "the byte outside it is exactly what the host's own pass wrote");

    game_host_close(&host);
}

/*
 * Three turns on a tree with nothing happening. The framework's side of the route is the
 * interesting one - it does nothing - and the host's side is the one a shell cannot see for it: its
 * own pass ran on every one of them, and the page is still on screen because the layer kept the
 * frame it last drew.
 */
static void a_quiet_tree_costs_the_framework_everything_and_the_host_nothing(void) {
    game_host host;

    if (!open_host(&host)) {
        CF_CHECK(false, "the host's context and renderer both start");
        return;
    }

    game_host_frame(&host, 1.0f / 60.0f);

    const uint32_t inked = host.inked;
    const uint32_t submitted = host.submits;
    const uint32_t turned = host.tints;

    game_host_frame(&host, 1.0f / 60.0f);
    game_host_frame(&host, 1.0f / 60.0f);

    printf("quiet turns  submits=%u (was %u) builds=%u turns=%u (was %u) presents=%u inked=%u\n",
           host.submits, submitted, host.builds, host.tints, turned, host.presents, host.inked);

    CF_CHECK(host.submits == submitted && host.builds == 1u,
             "two turns with nothing to say cost no submit and no build");
    CF_CHECK(host.tints == turned + 2u, "and the host drew its own pass on both of them anyway");
    CF_CHECK(host.presents == 3u, "every turn reached the present, the quiet ones included");
    CF_CHECK(host.inked == inked, "the page covers the same patch it covered before it went quiet");
    CF_CHECK(scene_changed(&host, 8u, 8u), "so the target still carries the page where it stood");
    CF_CHECK(scene_stands(&host, GAME_WIDTH - 2u, GAME_HEIGHT - 2u),
             "and still leaves the byte outside the damage to the host");
}

/*
 * A press, aimed by the key the button carries. The handler is the host's own function, it writes
 * the host's own memory, and the frame after it draws what that memory says - which is the
 * direction an overlay is meant to go in: input arrives as events, and comes back as bytes.
 */
static void a_press_on_the_box_reaches_the_hosts_handler(void) {
    game_host host;

    if (!open_host(&host)) {
        CF_CHECK(false, "the host's context and renderer both start");
        return;
    }

    game_host_frame(&host, 1.0f / 60.0f);

    const uint32_t before = digest_of(&host);
    const char *const asked = "nothing asked yet";

    CF_CHECK(strcmp(host.said, asked) == 0, "the page starts by saying nobody has pressed it");

    game_host_click(&host, "count");
    game_host_frame(&host, 1.0f / 60.0f);

    printf("after press  presses=%u builds=%u submits=%u said=\"%s\" moved=%s\n", host.presses,
           host.builds, host.submits, host.said, digest_of(&host) != before ? "yes" : "no");

    CF_CHECK(host.presses == 1u, "the handler the host wrote is what the tree called");
    CF_CHECK(host.builds == 2u && host.submits == 2u, "and the press cost exactly one more frame");
    CF_CHECK(strcmp(host.said, asked) != 0, "the handler moved the memory the next build reads");
    CF_CHECK(digest_of(&host) != before,
             "and the bytes on the host's target changed because of it");
}

/*
 * The upload was the host's to give back. The release has to be seen by the page, which the
 * framework cannot do on its own - a host that changes state its own declaration reads has to wake
 * the tree, or the box keeps drawing a number the renderer stopped answering. Waking is what this
 * case is mainly here to keep: without it the turn after the release is idle and the stale sprite
 * stays on screen.
 */
static void an_id_the_host_gives_back_stops_drawing(void) {
    game_host host;

    if (!open_host(&host)) {
        CF_CHECK(false, "the host's context and renderer both start");
        return;
    }

    game_host_frame(&host, 1.0f / 60.0f);

    const cf_rect *const box = game_host_rect_of(&host, "sprite");

    CF_CHECK(box != NULL && box->width > 0.0f && box->height > 0.0f, "the page laid the box out");

    const uint32_t x = (uint32_t)(box->x + box->width / 2.0f);
    const uint32_t y = (uint32_t)(box->y + box->height / 2.0f);
    const cf_rect where = *box;
    const uint32_t retired = host.sprite_id;
    uint8_t texel[4];

    memcpy(texel, game_host_pixel(&host, x, y), sizeof texel);
    CF_CHECK(!scene_stands(&host, x, y),
             "and the point in it carries the sprite the host uploaded");

    game_host_release(&host);

    const uint32_t turned = host.submits;

    game_host_frame(&host, 1.0f / 60.0f);

    printf("after give   held=%u submits=%u (was %u) drawn=%u skipped=%u\n", host.layer.held,
           host.submits, turned, host.layer.drawn, host.layer.skipped);

    CF_CHECK(host.layer.held == 0u, "the renderer holds nothing the host gave back");
    CF_CHECK(host.submits == turned + 1u,
             "and the host's own wake cost a frame, which is what noticed the release");
    CF_CHECK(host.layer.skipped == 1u, "the box whose upload went back draws no image byte");

    const cf_rect *const kept = game_host_rect_of(&host, "sprite");

    CF_CHECK(kept != NULL && kept->width > 0.0f && kept->height > 0.0f,
             "the box itself stays where the layout put it");
    CF_CHECK(memcmp(game_host_pixel(&host, x, y), texel, sizeof texel) != 0,
             "and the byte it covered reads the page underneath rather than the sprite");

    /* The host cleared its own declaration, so the page stopped naming the number by itself. What
     * the renderer owes is a separate promise and has to be asked separately: a stream that still
     * carries an id that was handed back draws nothing. Without this the release would be proven by
     * the host's tidiness rather than by the backend a less careful host would still depend on. */
    const uint32_t target = digest_of(&host);
    const cf_command stale[] = {
        (cf_command){.kind = CF_COMMAND_IMAGE, .rect = where, .texture = retired}};

    host.ui.submit(host.ui.user_data, stale, 1u);

    CF_CHECK(retired != 0u && host.layer.drawn == 0u && host.layer.skipped == 1u,
             "the retired number is refused by the renderer as well");
    CF_CHECK(digest_of(&host) == target, "and refusing it moved no byte of the host's target");
}

/*
 * The teardown, and what a host may still assume afterwards: the frame's bytes came back, the
 * counts it had reached are the ones it left with, and a stream handed to a renderer that no longer
 * has an output is accepted and draws nothing. The last part is the renderer's guard rather than
 * the host's, so it is called directly here - a host that only stopped calling would prove nothing
 * about it.
 */
static void the_destroy_hands_the_output_back(void) {
    game_host host;

    if (!open_host(&host)) {
        CF_CHECK(false, "the host's context and renderer both start");
        return;
    }

    game_host_frame(&host, 1.0f / 60.0f);

    const uint32_t drawn = host.layer.drawn;
    const uint32_t submitted = host.submits;
    const uint32_t before = digest_of(&host);

    game_host_close(&host);

    host.ui.submit(host.ui.user_data, NULL, 0u);
    game_host_frame(&host, 1.0f / 60.0f);

    printf("closed       pixels=%s drawn=%u (was %u) submits=%u (was %u) kept=%s\n",
           host.layer.pixels == NULL ? "handed back" : "still held", host.layer.drawn, drawn,
           host.submits, submitted, digest_of(&host) == before ? "yes" : "no");

    CF_CHECK(host.layer.pixels == NULL, "the destroy gave the frame's bytes back");
    CF_CHECK(host.layer.drawn == drawn, "a stream handed to it after that drew no byte");
    CF_CHECK(host.submits == submitted, "and the host's own counter says it never ran again");
    CF_CHECK(host.layer.held == 0u, "nothing the host uploaded outlived the teardown");
    CF_CHECK(digest_of(&host) == before,
             "the target the host still owns reads what it read before");
}

int main(void) {
    CF_RUN(the_page_lands_on_the_bytes_the_host_owns);
    CF_RUN(a_quiet_tree_costs_the_framework_everything_and_the_host_nothing);
    CF_RUN(a_press_on_the_box_reaches_the_hosts_handler);
    CF_RUN(an_id_the_host_gives_back_stops_drawing);
    CF_RUN(the_destroy_hands_the_output_back);

    return CF_REPORT();
}
