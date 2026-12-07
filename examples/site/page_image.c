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
    box.name = cf_string_of("A photograph the backend decoded and uploaded");

    /* The file comes in with the extent it has, and a photograph is wider than the measure this
     * column is set in. One axis is stated and the ratio the picture carries settles the other:
     * a box that stated both would squash the file, and one that stated neither would push the
     * page past its own width. */
    if (view->image->height > 0.0f) {
        box.style.width = CF_PT(PREVIEW_BOX_WIDTH);
        box.style.aspect_ratio = view->image->width / view->image->height;
    }

    return box;
}

static const char *const shown[] = {
    "/* the driver loads once, at startup, and keeps the answer */",
    "cf_image_content photo;",
    "backend.load_image(backend.user_data, \"example.jpg\", &photo);",
    "",
    "cf_node box = cf_image(ctx, \"photo\", &photo);",
    "box.name = cf_string_of(\"A photograph the backend decoded\");",
};

static const char *const sized[] = {
    "/* the content's own extent sizes the box unless the build states one */",
    "box.style.width = CF_PT(64.0f);",
    "box.style.aspect_ratio = content->width / content->height;",
    "/* one axis stated and the ratio settles the other, the way CSS's aspect-ratio does; the",
    " * device maps the whole texture into the rect the layout placed, so a box that stated both",
    " * axes would squash the picture into it */",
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
                   "read answers false and leaves the box with nothing to draw. The picture on "
                   "this page is a file the build fetched rather than one the repository keeps, "
                   "and where a machine got nothing the page falls back to a pattern it uploads "
                   "by hand - the box is the same box either way."),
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
