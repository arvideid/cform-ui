#include "cf/node.h"

#include "node/internal.h"

/*
 * How long a caret stands, and how long it stays away, in seconds. A platform picks one
 * rate for its whole screen rather than one per box - Windows names 530 ms for a half -
 * and a period much longer than a second reads as a caret that has stopped rather than as
 * one that is blinking.
 */
#define CARET_HALF_SECONDS 0.53f

/*
 * The pipeline cf_frame_begin through cf_paint, composed in the one order the
 * layers may run: the declaration is diffed while the build's page still
 * lives on this frame's stack, the resolver rewrites what the diff built, the
 * layout reads the styles the resolver left, and the paint walks the rects the
 * layout wrote.
 *
 * The interval is handed in rather than read: measuring the wall belongs to
 * whoever waited on it, so the shell reports what passed between its frames and
 * a caller stepping the pipeline itself states what a frame covers. The build's
 * pointer is handed through for the same reason - the frame knows the context it
 * declares into, and only the host knows what else its page reaches.
 */
void cf_frame_run(cf_ctx *ctx, cf_build_fn build, void *user_data, cf_size offer, float seconds,
                  cf_command_list *out) {
    if (ctx == NULL || build == NULL || out == NULL) {
        return;
    }

    /* A host that measures its own interval may hand a negative or NaN
     * reading from a broken clock or a first frame with no predecessor.
     * Clamping to zero means tweens hold still rather than jumping or
     * poisoning every later arithmetic that reads frame_seconds. */
    if (!(seconds >= 0.0f)) {
        seconds = 0.0f;
    }

    cf_frame_begin(ctx);
    /* The frame replaces the stream rather than adding to it: a list carried
     * over from an earlier run would append onto pointers into the arena that
     * cf_frame_begin has just cleared. Zeroing it hands cf_paint an empty list
     * to fill from scratch, so the run's output is only this frame's commands. */
    *out = (cf_command_list){0};
    /* The begin clears it, so the run is the one that states it. */
    ctx->frame_seconds = seconds;
    /*
     * The caret's clock moves by the same interval every tween reads, and it moves in
     * halves: each one that passes turns the caret over and leaves the remainder of the
     * count behind, so a page left open for an hour blinks at the same rate as one that
     * just opened, and no float grows large enough to stop noticing the difference.
     *
     * A person who asked for less motion gets a mark that stands: the clock does not run, so
     * nothing turns over between this frame and the next and the ask below is never made. This
     * is the only place the preference is read inside the engine, because the caret is the only
     * thing this library moves without being told to - a pane a hand is still holding is the
     * hand's motion rather than the page's.
     */
    if (!ctx->reduce_motion) {
        ctx->caret_clock += seconds;

        while (ctx->caret_clock >= CARET_HALF_SECONDS) {
            ctx->caret_clock -= CARET_HALF_SECONDS;
            ctx->caret_dark = !ctx->caret_dark;
        }
    }

    const cf_node root = build(ctx, user_data);
    const uint32_t root_slot = cf_diff(ctx, &root);
    cf_frame_resolve(ctx);
    cf_frame_layout(ctx, (cf_available){.width = CF_PX(offer.width), .height = CF_PX(offer.height)},
                    (cf_point){0.0f, 0.0f});
    cf_paint(&ctx->frame, cf_frame_tree(ctx), ctx->rects, root_slot,
             (cf_rect){0.0f, 0.0f, offer.width, offer.height}, out);

    /*
     * A caret that stood this frame has a next half to be seen in, and the resolver is the
     * pass that learned whether one did. The ask is the remainder of the half rather than
     * the whole of it, so the wake lands where the clock says the turn comes: a page
     * holding a keyboard costs the shell two frames a second, and a page holding none costs
     * it none.
     */
    if (ctx->caret_stood && !ctx->reduce_motion) {
        cf_request_frame_after(ctx, CARET_HALF_SECONDS - ctx->caret_clock);
    }
}

float cf_frame_seconds(const cf_ctx *ctx) {
    return ctx == NULL ? 0.0f : ctx->frame_seconds;
}

void cf_request_frame(cf_ctx *ctx) {
    if (ctx == NULL) {
        return;
    }

    ctx->frame_requested = true;
}

bool cf_frame_requested(const cf_ctx *ctx) {
    return ctx != NULL && ctx->frame_requested;
}

void cf_request_frame_after(cf_ctx *ctx, float seconds) {
    /* NaN, a negative and zero all ask for nothing: a deadline a shell cannot sit out
     * is a wake with nothing to say, and the build that meant "soon" has the frame ask
     * for that. The test is written against seconds so a NaN fails it rather than
     * comparing its way past a `seconds < 0` guard. */
    if (ctx == NULL || !(seconds > 0.0f)) {
        return;
    }

    /* The shortest ask wins, so one ticking row on a page cannot hold the whole shell
     * out to the interval of the slowest. */
    if (ctx->frame_deadline <= 0.0f || seconds < ctx->frame_deadline) {
        ctx->frame_deadline = seconds;
    }
}

cf_opt_seconds cf_frame_deadline(const cf_ctx *ctx) {
    /* The tag is made here rather than kept beside the number: a shortest ask can only
     * ever be positive, so the one length no ask reaches is the one that means none. */
    if (ctx == NULL || !(ctx->frame_deadline > 0.0f)) {
        return (cf_opt_seconds){0};
    }

    return (cf_opt_seconds){.present = true, .value = ctx->frame_deadline};
}

void cf_request_quit(cf_ctx *ctx) {
    if (ctx == NULL) {
        return;
    }

    ctx->quit_requested = true;
}

bool cf_quit_requested(const cf_ctx *ctx) {
    return ctx != NULL && ctx->quit_requested;
}
