/*
 * Image: a texture the backend uploaded, drawn into a box the layout placed.
 *
 * A page cannot upload anything - a texture is a device's number, and the layer above the
 * backend never sees one - so the driver hands this page its picture through the table of
 * values and the page only says where to put it. On a tab and in a window there is one; in the
 * headless tier, which has no device to ask, the box says so instead of drawing a number that
 * names nothing.
 */
#include "pages.h"

#define IMAGE_KEY "cf/site/image"

static cf_node image_demo(cf_ctx *ctx, const site_view *view) {
    if (view->image == NULL) {
        return site_aside(ctx, view,
                          "This build has no texture to show: a picture is uploaded by the "
                          "driver, and the tier that builds these pages has no device to upload "
                          "it to.");
    }

    cf_node box = cf_image(ctx, IMAGE_KEY, view->image);
    /* A picture says nothing to a person who cannot see it, and a file's name is not the
     * sentence. The words are the box's name, and that is what the semantic tree reports. */
    box.name = cf_string_of("The cform mark");

    return box;
}

static const char *const shown[] = {
    "/* the driver loads once, at startup, and keeps the answer */",
    "cf_image_content logo;",
    "backend.load_image(backend.user_data, \"mark.png\", &logo);",
    "",
    "cf_node box = cf_image(ctx, \"logo\", &logo);",
    "box.name = cf_string_of(\"The cform mark\");",
};

static const char *const sized[] = {
    "/* the content's own extent sizes the box unless the build states one */",
    "box.style.width = CF_PT(64.0f);",
    "box.style.height = CF_PT(64.0f);",
    "/* the device maps the whole texture into the rect the layout placed, so the",
    " * box is the crop */",
};

static const char *const words[] = {
    "ctx",
    "name",
    "content",
};

static const char *const meanings[] = {
    "The context this frame is being declared into.",
    "The box's name, so the same picture keeps its slot across rebuilds and a page can be "
    "rebuilt without the texture being uploaded again.",
    "The texture to draw and the extent it holds in logical points. It is borrowed, so it has to "
    "outlive the frame that declares the box - which is why it is the driver's to keep.",
};

cf_node site_page_image(cf_ctx *ctx, const site_view *view) {
    const cf_node usage = site_section(
        ctx, view, "Usage", "usage",
        (cf_node[]){
            site_p(ctx, view,
                   "An image box paints what the backend issued when the pixels were uploaded. "
                   "Reading the file and uploading it are the backend's job: a path goes through "
                   "its decoder and comes back as a texture and an extent, and a format it cannot "
                   "read answers false and leaves the box with nothing to draw."),
            site_panel(ctx, view, sized, SITE_COUNT(sized)),
            site_aside(ctx, view,
                       "Upload once and keep the answer. An upload per frame is a texture per "
                       "frame, and the number the answer carries is the host's to retire when no "
                       "frame in flight can name it any more."),
        },
        3u);

    const cf_node blocks[] = {
        site_preview(ctx, view, (cf_node[]){image_demo(ctx, view)}, 1u),
        site_panel(ctx, view, shown, SITE_COUNT(shown)),
        usage,
        site_section(ctx, view, "Arguments", "arguments",
                     (cf_node[]){site_pairs(ctx, view, SITE_FACE_MONO, words, meanings,
                                            SITE_COUNT(words), TERM_WIDTH)},
                     1u),
    };

    return site_page(ctx, view, "Image", "image",
                     "Displays a texture the backend uploaded, into a box the layout placed.",
                     blocks, SITE_COUNT(blocks));
}
