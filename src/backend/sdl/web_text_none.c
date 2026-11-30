/*
 * The words a reader is owed as text, on a platform with no browser to hold them.
 *
 * A window has no editable box to hand a run to and no clipboard selection of its
 * own to fill, so the offer goes nowhere and says so. The answer stays in the link
 * because the alternative is a preprocessor branch in the page that asks, and the
 * page is the code a custom host copies: it should read as one program on every
 * platform. A host that wants text out of a window has the clipboard pair for it.
 */
#include "cf/backend.h"

bool cf_web_offer_text(const char *utf8) {
    (void)utf8;

    return false;
}
