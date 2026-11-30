/*
 * The words a reader is owed as text.
 *
 * A drawing has no words for a browser to highlight, so the run a page is pointing
 * at is handed to the browser's own editable box: the box is focused and its whole
 * contents selected, which makes Ctrl+C, a right-click menu and a mobile long-press
 * the browser's to answer - no permission asked, nothing for the frame to keep, and
 * no caret model to write. The box is one the shell may style: where the document
 * carries a `#cf-copy` of its own, that one is used rather than a second built here.
 *
 * Compiled only for Emscripten. Everywhere else web_text_none.c answers the same
 * question with false, so a page that offers text needs no conditional of its own
 * and a host without a browser is told the offer went nowhere.
 */
#include <emscripten.h>

#include "cf/backend.h"

bool cf_web_offer_text(const char *utf8) {
    if (utf8 == NULL || utf8[0] == '\0') {
        return false;
    }

    /* One for the run that landed in the box and is selected now, zero for a
     * document with no body to hold one. */
    return MAIN_THREAD_EM_ASM_INT(({
                                      const run = UTF8ToString($0);

                                      if (run.length == 0) {
                                          return 0;
                                      }

                                      let box = document.getElementById('cf-copy');

                                      if (box == null) {
                                          box = document.createElement('textarea');
                                          box.id = 'cf-copy';
                                          box.setAttribute('aria-label',
                                                           'Text this page is holding');
                                          box.spellcheck = false;
                                          box.style.position = 'fixed';
                                          box.style.left = '0px';
                                          box.style.top = '0px';
                                          box.style.width = '1px';
                                          box.style.height = '1px';
                                          box.style.padding = '0px';
                                          box.style.border = '0px';
                                          box.style.outline = 'none';
                                          box.style.resize = 'none';
                                          box.style.overflow = 'hidden';
                                          box.style.color = 'transparent';
                                          box.style.background = 'transparent';
                                          box.style.opacity = '0.01';
                                          /* One point one, and nearly clear, rather than hidden: a
                                           * box on `display: none` refuses focus, and focus is the
                                           * whole of this. The size is a browser's own - a box
                                           * under sixteen points is one a mobile tab zooms the page
                                           * to when it is focused, which is a thing a reader never
                                           * asked for. */
                                          box.style.fontSize = '16px';
                                          document.body.appendChild(box);

                                          if (box == null) {
                                              return 0;
                                          }
                                      }

                                      box.value = run;
                                      box.focus({preventScroll : true});
                                      box.setSelectionRange(0, run.length);

                                      return 1;
                                  }),
                                  utf8) != 0;
}
