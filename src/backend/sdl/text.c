#include <SDL3_ttf/SDL_ttf.h>

#include "internal.h"

/*
 * A line is rasterized, uploaded and dropped in the submit that draws it: the
 * stream carries a handful of lines per frame, its text bytes are borrowed for
 * the call alone, and a cache keyed on them would first have to own a copy of
 * what it keys on.
 */
static void draw_surface(SDL_Renderer *renderer, SDL_Surface *surface, float x, float y,
                         float scale) {
    SDL_Texture *texture = SDL_CreateTextureFromSurface(renderer, surface);

    if (texture == NULL) {
        cf_logf(CF_LOG_BACKEND, "backend: text did not upload: %s", SDL_GetError());
    } else {
        const SDL_FRect dst = {x, y, (float)surface->w * scale, (float)surface->h * scale};
        SDL_RenderTexture(renderer, texture, NULL, &dst);
        SDL_DestroyTexture(texture);
    }

    SDL_DestroySurface(surface);
}

void sdl_draw_text(SDL_Renderer *renderer, const cf_command *command, float scale) {
    TTF_Font *font = command->font.handle;

    if (font == NULL || (command->text.chars == NULL && !command->ellipsis)) {
        return;
    }

    const SDL_Color ink = {command->color.red, command->color.green, command->color.blue,
                           command->color.alpha};

    float x = command->rect.x * scale;
    const float y = command->rect.y * scale;

    /*
     * The order a run travels in belongs to the run, but SDL_ttf keeps it on the font, and the
     * stack's faces are one handle each, borrowed for every run that reads through them: the order
     * is taken for the length of the rasterization and handed back before anything is uploaded, or
     * a later command reads in an earlier one's order. A face that was never asked answers
     * TTF_DIRECTION_INVALID, which is the order the library shapes Latin text in already.
     *
     * A library built without shaping refuses the ask and keeps the order it had, which leaves the
     * run's letters in logical order under the place the layout gave them - the degradation
     * cf_font_sdl reports once when the face opens, so a line still draws quietly here.
     */
    const TTF_Direction found = TTF_GetFontDirection(font);
    (void)TTF_SetFontDirection(font, command->rtl ? TTF_DIRECTION_RTL : TTF_DIRECTION_LTR);

    SDL_Surface *line = NULL;
    SDL_Surface *mark = NULL;

    /* A run the fallback's closing sign opened carries the mark and no bytes.
     * Rasterizing none would answer with a surface of no width, an upload of
     * nothing and the mark in the place it already lands, so the stretch is
     * skipped rather than because the run would come out wrong. */
    if (command->text.chars != NULL && command->text.length > 0u) {
        line = TTF_RenderText_Blended(font, command->text.chars, command->text.length, ink);
    }

    if (command->ellipsis) {
        mark = TTF_RenderGlyph_Blended(font, CF_ELLIPSIS, ink);
    }

    /* Handing the face back cannot fail: an order this call could take is one the font already
     * held, and the ask it refused left the font where it found it. */
    (void)TTF_SetFontDirection(font, found);

    if (line == NULL && command->text.chars != NULL && command->text.length > 0u) {
        if (mark != NULL) {
            SDL_DestroySurface(mark);
        }
        cf_logf(CF_LOG_BACKEND, "backend: line did not rasterize: %s", SDL_GetError());
        return;
    }

    if (mark == NULL && command->ellipsis) {
        if (line != NULL) {
            SDL_DestroySurface(line);
        }
        cf_logf(CF_LOG_BACKEND, "backend: ellipsis did not rasterize: %s", SDL_GetError());
        return;
    }

    /* The cap closes the run at the edge the run ends at: the right for text that travels left,
     * the left for text that travels right. The measured run counts the cap in its width either
     * way, so the two surfaces together still fill the stretch the layout placed. */
    if (command->rtl && mark != NULL) {
        const float across = (float)mark->w * scale;
        draw_surface(renderer, mark, x, y, scale);
        x += across;
    }

    if (line != NULL) {
        const float width = (float)line->w * scale;
        draw_surface(renderer, line, x, y, scale);
        x += width;
    }

    if (!command->rtl && mark != NULL) {
        /* The measured run already counts the ellipsis's advance, so the mark lands
         * where this run's glyphs stopped rather than past the box. */
        draw_surface(renderer, mark, x, y, scale);
    }
}
