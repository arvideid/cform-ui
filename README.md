# cform

[![Build](https://github.com/Arvideid/cform-ui/actions/workflows/ci.yml/badge.svg)](https://github.com/Arvideid/cform-ui/actions/workflows/ci.yml)
[![License: MIT](https://img.shields.io/badge/License-MIT-yellow.svg)](LICENSE)

A UI toolkit in C17 — the CSS box model, flexbox and grid layout, text measurement, and a
declarative node tree. In other words: the part of a browser that turns nested boxes into
pixels, without the HTML parser, the stylesheet engine, or 100 MB of runtime.

**Docs:** <https://arvideid.github.io/cform-ui/>

**Status:** feature-complete since 0.6.0, and the API is frozen. Everything under `include/cf/` is
what a host compiles against; a name is there because a program outside this tree is meant to call
it, and CI fails a build that adds one without saying who. What can still break is the line between
minor versions — while the major is 0, `0.N → 0.N+1` is the break boundary, and 0.6.0 moved 99
items over the last tag. What will not happen is scope creep: the things a desktop toolkit owes and
this one does not are listed under [what it isn't](#what-its-good-at-and-what-it-isnt), and they are
not coming.

## Why this exists

Choosing a GUI for a C project usually means picking between a framework ten times the size
of the app and hand-rolling rectangles in SDL for the fourth time. I wanted the middle
option: layout math that follows the real spec instead of approximating it, no C++ and no
code generation, small enough to read end to end, and fast enough to link into a small tool
without an argument. It's a side project I use for my own programs, so the parts that get in
my way are the parts that get fixed next.

## If you know CSS, you already know this

A style is a struct, and the property names are the ones you expect:

```css
.card {
  display: flex;
  flex-direction: row;
  justify-content: space-between;
  align-items: center;
  column-gap: 12px;
  padding: 16px;
  border-radius: 8px;
}
```

```c
cf_style card = cf_style_default();
card.direction = CF_DIRECTION_ROW;
card.justify_content = CF_JUSTIFY_SPACE_BETWEEN;
card.align_items = CF_ALIGN_CENTER;
card.column_gap = CF_PT(12.0f);
card.padding = (cf_box){CF_PT(16.0f), CF_PT(16.0f), CF_PT(16.0f), CF_PT(16.0f)};
card.radius = 8.0f;
```

Lengths are tagged values instead of parsed strings, so a zero is never confused with no
declaration: `CF_PT(0.0f)` is `0px` where `CF_AUTO` is `auto`. The others read the way you'd
expect — `CF_PT(24.0f)` is `24px`, `CF_PERCENT(50.0f)` is `50%`, `CF_FR(1.0f)` is `1fr`.
Padding takes four sides because there's no CSS shorthand yet.

The rest of the concepts map just as directly:

| Frontend | cform |
| --- | --- |
| A `<div>` in the DOM | a `cf_node` — one box, named by an integer rather than a pointer |
| Nesting markup | nesting calls: `CF_COL(ctx, style, header, body, footer)` |
| `useState` in a component | `cf_state(ctx, key, size)` — answers the same bytes next frame |
| A `key` in a list | two numbers rather than a string: `cf_item_key(cf_ctx_key(ctx, "mail"), index)` |
| A CSS class / design tokens | the `cf_theme` — a resting box per widget family |
| `:hover`, `:active`, `:focus` | `cf_variant` per state, applied by the resolver |
| React re-rendering your tree | `build` describing the whole screen each frame, diff decides |
| Bubbling, `stopPropagation()` | handlers run upward from the box the pointer hit; `cf_stop` ends the walk |
| Layout → paint → composite | `cf_layout` → `cf_paint` → a `cf_backend` |

What you *don't* get: no markup, no selectors, no cascade, no media queries. Styles are
structs in C, which is what keeps the engine readable and the binary small. A thing the machine
knows about — whether its person wants less motion — reaches the framework only when the host
says so, at `cf_app_config` or `cf_set_reduce_motion`.

## Two habits to swap

**You don't keep the widget.** If you learned UI as objects, the reflex is to hold the
button and mutate it: `button_set_text(b, "Saved")`. There is nothing to hold. `build`
answers "what should the screen look like right now", cform compares that answer with the
previous one, and changes what differs. Updating the screen means returning different nodes.

**Identity is a name, not a pointer.** Nodes are rebuilt as plain values, so what makes the
button in frame 400 the *same* button as in frame 1 is the string `"greet"`. That name is
what carries hover, keyboard focus, a scroll offset, a caret, and anything you put in
`cf_state`. A list row is data rather than a word you typed, so its key is two numbers —
the list's name and the row's index — and a window that scrolls through ten thousand rows
never hands the framework ten thousand strings to keep. Think of it as React's `key`, except
it's how every stateful widget works rather than an escape hatch for lists.

## The shortest program that does something

A button that prints when you click it.

```c
#include <stdio.h>

#include "cf/app.h"     /* the run loop          */
#include "cf/build.h"   /* CF_COL, CF_ROW        */
#include "cf/widget.h"  /* cf_label, cf_button   */

/* What the run owns and a single frame does not: the colors and the font. */
typedef struct hello {
    const cf_theme *theme;
    cf_font font;
    cf_text_stack fonts;
} hello;

static void say_hello(cf_ctx *ctx, cf_id node, void *user_data) {
    (void)ctx, (void)node, (void)user_data;
    printf("hello\n");
}

/* Called whenever cform needs to know what the screen should look like. */
static cf_node build(cf_ctx *ctx, void *user_data) {
    const hello *const host = user_data;
    const cf_node text = cf_label(ctx, cf_string_of("press me"), &host->fonts,
                                 host->theme->on_ink);
    const cf_node button = cf_button(ctx, "greet", say_hello, NULL, &text, 1u);

    return CF_COL(ctx, host->theme->page, button);
}

int main(void) {
    hello host = {.theme = cf_theme_default()};
    host.font = cf_font_sdl("Lato-Regular.ttf", 14.0f);
    host.fonts = (cf_text_stack){.fonts = &host.font, .count = 1u};

    cf_app_run(&(cf_app_config){.build = build, .build_user_data = &host,
                                .theme = host.theme, .fonts = &host.fonts,
                                .backend = cf_backend_sdl(&(cf_sdl_config){
                                    .title = "hello", .width = 480u, .height = 320u})});
}
```

Nothing is registered, subscribed to, or torn down. `cf_app_run` opens the window and calls
`build` as often as the screen needs. The font is the one thing the host holds on to and gives back: it
belongs to the platform that opened it, so a program that wants it closed calls `cf_font_sdl_close`
before the window goes away.

## What happens in a frame

```
build()      resolve       layout        paint        backend
describe  →  theme +    →  flex / grid →  list of   →  SDL, WebGL,
the boxes    style          measurement    shapes       your driver
```

Five stages every frame, and any of them works alone — you can take `cf_layout` and never
open a window. One rule worth knowing coming from the DOM: the whole page of one frame is
cut from a single arena that is emptied when the frame ends, so a node, a style, or a string
you hand in only has to stay alive until the next build.

## Try it

You need [CMake](https://cmake.org/) 3.25+, [Ninja](https://ninja-build.org/) and a C17
compiler ([GCC](https://gcc.gnu.org/) or [Clang](https://clang.llvm.org/)).

```sh
cmake --preset dev -DCFORM_WITH_SDL_BACKEND=ON   # set up a Debug build
cmake --build --preset dev                        # compile everything
ctest --preset dev                                # run the tests
build/dev/bin/gallery                             # open the demo window
```

The first configure downloads [SDL3](https://github.com/libsdl-org/SDL), which is what opens
a window. Leave the SDL flag off and nothing is downloaded: the engine never needs one.

`gallery` is a scrolling page with every widget on it, and it reacts — type in the field,
drag the scrollbars, watch the animated box, turn a paragraph's reading edge. Resize the window
and every line of text re-wraps to the new width. **F12** prints frame numbers on screen.

The same page runs in a browser tab through [Emscripten](https://emscripten.org/) (needs
`EMSDK` in the environment):

```sh
cmake --preset web && cmake --build --preset web
```

That emits one self-contained `build/wasm/bin/gallery.html`, so a double-click opens it.

One gotcha: `cf_font_sdl` wants a path to a `.ttf` that opens. If it doesn't, the window, the
button and the click all still work but the text is invisible. The demo build downloads
`build/dev/fonts/Lato-Regular.ttf` and passes that path in.

## The docs

**<https://arvideid.github.io/cform-ui/>** is the whole documentation, and cform draws it —
the same engine, the same command stream any program ships. It covers taking cform into a
build, the words the source uses for its own parts, the full API, how to write your own
backend, and what's finished versus what isn't. There's a plain-text version of every page
linked from the same site, because a canvas can't be selected or searched.

Only [docs/bench.md](docs/bench.md) lives in the repo: timing numbers belong beside the rig
that prints them and the machine they were printed on.

## What it's good at, and what it isn't

- **Layout that is right, not approximately right.** Flexbox follows the
  [CSS specification](https://www.w3.org/TR/css-flexbox-1/) and is scored against
  [Yoga](https://github.com/facebook/yoga)'s own test cases rather than ours.
- **Doing nothing cheaply.** A screen that hasn't changed skips the frame whole. The one thing
  the engine moves by itself, the caret in the field holding the keyboard, asks a resting shell for
  a wake at the end of each half-second rather than a frame every sixtieth — and a person who asked
  for less motion gets a mark that stands lit and no wake at all.
- **Staying readable.** C17, no templates, no generated code, one layer per directory.
- **Text that reads either way, and breaks where a person would.** A paragraph states which edge its
  lines begin from, so a page written to the left keeps its layout when its direction is turned; the
  bytes stay in the order they were written, and Latin and digits inside a right-to-left paragraph
  keep their own order. A line is cut between characters rather than between the bytes of one, so a
  letter keeps the marks written on it, a joined family stays one family, and the face that draws a
  character draws all of it. A reader who wants bigger letters changes the fonts the host holds, and
  the next frame is measured with them.
- **Going where C goes**, browser tabs included.
- **A page that can be asked to be louder.** Two theme tables ship: the default, and
  `cf_theme_high_contrast()`, which trades tone for edge — a black border where the default keeps a
  hairline a few tones off its own fill, a bigger square to strike, and ink that reads 21:1 against
  its page. It is an ordinary `cf_theme`, so a host asks for it the same way it asks for any design:
  `cf_use_theme`. The gallery's last chapter draws the same page out of both and prints the ratios it
  was measured with.

It is not a CSS engine, not a widget catalog, not an application framework. The widgets are
the basic ones — label, button, checkbox, radio group, slider, progress bar, text field, image,
scroller, virtualized list — so a dropdown or a date picker is yours to compose, which is rather
the point.

## Using it in your own project

```sh
cmake --install build/dev --prefix /where/you/want
```

```cmake
find_package(cform-ui REQUIRED CONFIG)
target_link_libraries(my_app PRIVATE cform::cf_app)   # or cform::cf_layout alone
```

`add_subdirectory` works the same way; `pkg-config --cflags --libs cform` covers non-CMake
builds. Neither route remembers where the package was built: install it, move the tree somewhere
else, and both still find it — the `package` job in CI moves it and builds against what landed.
A build that wants only the layout engine needs nothing from the network either, since SDL's
sources are the sole download and they are read only when the SDL backend is asked for.
The SDL backend is left out unless you ask for it with `CFORM_INSTALL_SDL_BACKEND=ON`, because
it is the one floor that carries a dependency. Asking for it changes where SDL comes from: the
build looks for `SDL3` and `SDL3_ttf` as *packages* instead of fetching sources, since a library
installed for someone else may only name targets they can look up too. So stage SDL first —
`cmake --install` of a build configured with `-DSDL_INSTALL=ON -DSDLTTF_INSTALL=ON` does it — then
configure this project with that prefix in `CMAKE_PREFIX_PATH`. The package file finds the two
dependencies again with `find_dependency`, and a consumer that asks for `cform::cf_backend_sdl`
says nothing about SDL at all. CI walks that whole route and runs what it links under SDL's dummy
video driver, so the proof needs no display.

Before you write your own page, four examples are worth reading:
[`examples/gallery.c`](examples/gallery.c) uses every widget,
[`examples/layout_only.c`](examples/layout_only.c) is the layout engine as a program that
links nothing else, [`examples/host_loop.c`](examples/host_loop.c) is the toolkit without
its loop, for when you already have one, and
[`examples/game_host.c`](examples/game_host.c) puts the page over a scene the host draws
itself: it fills a `cf_backend` by hand, keeps its own textures and its own target, and takes
from the frame only the boxes the page asked to be laid over its art.

A host loop of its own asks for page-keeping the way the shell does: `cf_ctx_new` takes a small
config — how big a frame may start, which theme, where copied text goes, whether less motion
was asked for — and `cf_ctx_free` gives the whole thing back. The context is opaque, so a host
keeps the pointer wherever it suits and reads the frame through the doors next to it:
`cf_frame_tree` for the view, `cf_frame_rect` for one box, `cf_slot_named` for a name, and
`cf_memory_of` for what the page is holding.

A host that draws its own scene still wants the frame to arrive as something it can check, and so
does a library before anyone claims to know what a screen looks like. That is what
`cf_backend_software` is for: the same command stream turned into RGBA bytes by a renderer with
no driver, no clock and no font in it, so a clip that cut a corner, a border that kept its ring
and an image that was handed back all read as the same bytes on every machine. Nothing here
floats past a rounded edge, and whether a letter looks like its letter stays SDL's to show and a
person's to judge. The `soft_render` tier compares those bytes, and
[docs/bench.md](docs/bench.md) publishes what drawing them costs.

The same host comes in two spellings, and the second one is the point of the
[`extern "C"` guards](https://en.cppreference.com/w/cpp/language/linkage) the public headers
carry: [`tests/unit/game_host.c`](tests/unit/game_host.c) is C, and
[`tests/unit/game_host_cxx.cpp`](tests/unit/game_host_cxx.cpp) is the same driver written as C++
against the same headers. C++ has no compound literals, so the second one names its configs —
which is what a supported C++ path costs, and why the headers do not claim more than it.

## Contributing

Issues are more use to me than pull requests, especially for anything that looks wrong on
screen. For code: run `clang-format` on the files you touched, keep one logical change per
[Conventional Commit](https://www.conventionalcommits.org/), and ask freely about why
something is the way it is.

MIT licensed. See [`LICENSE`](LICENSE).
