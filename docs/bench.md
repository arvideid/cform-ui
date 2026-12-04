# How fast it is

A **benchmark** is a program that does the same piece of work many times and
reports how long it took. This file records those numbers, so that when someone
makes the engine slower, the diff shows it instead of it becoming a rumour.

Run them yourself:

```sh
ctest --preset release -L bench   # the numbers below
ctest --preset dev -L bench       # Debug, roughly three times slower
```

Four programs in `tests/bench/` build a big screen and measure the work the
engine does on it. They check their arithmetic — positions, shape counts, bytes
held — but they never fail over timing, because a slow run is not a wrong run.
See [why not](#why-no-number-is-a-failing-test) at the bottom.

Each rig opens its stdout with `meta` lines naming the workload, compiler,
ISO C dialect and pointer width, and prints every measurement as a
`result <key>=<value> <unit>` line. The tables below are the same numbers
rendered for reading; `grep '^[meta] result\|^meta ' build/dev/.../bench.log`
recovers them if a reviewer wants to reproduce a table without typing it.

```text
meta format=1
meta rig=bench_layout workload=10k-deep-flex+flat-grid-3-column-extremes+measured-page+measured-grid
meta c_std=201710
meta bits=64
meta compiler=16.2.0
result deep_flex_10000_ms=23.3143 ms
result flat_grid_balanced_ms=8.0402 ms
result measured_10000_ms=3.5655 ms
result measured_10000_calls_per_leaf=3.0000 count
result measured_grid_balanced_calls_per_cell=12.0000 count
```

## Laying out a screen

`bench_layout` builds a tree and calls `cf_layout`. Best of nine runs on a Windows
desktop, MSYS2 UCRT64 GCC, against a 1280 × 720 space. Each run reports its
fastest of 50 layouts, because on a shared machine most of the clock belongs to
somebody else's process — the fastest pass is the one that describes the engine.
Every table here comes from one machine, MSYS2 UCRT64 GCC on a Windows desktop, and
each names the run it was printed from: an absolute that moves when you change the
machine is what makes these numbers read as ratios.

*Recorded at* `0.6.0`, on a Windows desktop with MSYS2 UCRT64 GCC 16.2.0. The
bench log CI archives on every build (`bench-<os>-<type>.log`) is the current
answer, and the release workflow keeps one named per version, so a reviewer
compares `0.6.0` against `0.4.0` instead of arguing from a table that stopped
being true quietly.

| shape of the tree | boxes | per layout | per box |
|---|---|---|---|
| nested rows and columns | 1,250 | 1.07 ms | 855 ns |
| nested rows and columns | 2,500 | 3.82 ms | 1 528 ns |
| nested rows and columns | 5,000 | 9.50 ms | 1 900 ns |
| nested rows and columns | 10,000 | 23.3 ms | 2 331 ns |
| one flat grid of 100 columns | 10,000 | 8.04 ms | 804 ns |
| column of auto-sized leaves carrying a callback | 10,000 | 3.57 ms | 357 ns |
| one flat grid of auto-sized leaves carrying a callback | 10,000 | 16.0 ms | 1 601 ns |

The nested tree is a complete binary tree of alternating rows and columns, a third
of the branches growing into the leftover space and a seventh claiming half the
width.

**The target is 2 ms for 10,000 boxes.** Flex misses it by 21.3 ms and the grid by
6.0 ms, so the goal is still open. Cost per box rises 2.7× across three doublings,
which is the shape of a search rather than a walk: the time stays near linear in the
boxes and the per-box figure is what finding the answer costs.

The last two rows are what a page of text looks like before anyone caches it:
each leaf carries a measure callback whose body just counts the ask, and the
rig prints that count beside the milliseconds. In the flex column every leaf
answers exactly three requests: min-content, max-content, then the height the words
need at the width the line shrank the item into. That third ask is what stops a
wrapped paragraph being stacked at the height of one long line, and here it costs
about 1.2×. Measuring a whole nested tree again at every level instead cost 30×
(17.5 ms became 583 ms), which is why the second measure is limited to content the
engine cannot see inside. In the grid every cell answers twelve -
`collect_contributions` sweeps items once per
axis and once per intrinsic mode, and the arrangement pass re-reads them.
That ratio, not the wall clock, is the number worth watching: it
will show a measure-cache regression before a millisecond does, and it is
why a text-preparation cache belongs on the grid path first.

## Building a screen and drawing it

`bench_node` reconciles a 10,000-box description through one context in five
modes: cold build, idle, diff+layout, warm-change (half the widths shift) and
churn (a different tree shape retires and rebuilds). `bench_paint` lays a page out at
the three sizes the rig names — a HUD, a desktop window, the 10,000-box
stress tree — repaints it with one third of the cells carrying a glyph and every fourth
a stroke, and turns the stream it emitted into bytes through the reference renderer.

| step | what happens | time |
|---|---|---|
| cold build | the description is seen for the first time | 9.07 ms |
| idle diff | the same description again, nothing changed | 6.82 ms |
| diff and layout | one whole frame of it | 9.65 ms |
| warm-change | half the cell widths moved, then diff+layout | 9.04 ms |
| churn | a structurally different tree replaces it | 7.91 ms |
| state-key lookup, 50 keys | a page with 50 widgets that keep a block each | 0.0032 ms |
| state-key lookup, 250 keys | the same page grown to 250 stateful widgets | 0.066 ms |
| state-key lookup, 1000 keys | and to 1 000 | 1.16 ms |

The state-lookup numbers show what `entry_of_key` currently costs: the sweep is
linear in the number of live entries, so the per-key time grows with the
square of the page's stateful widgets (roughly 64 ns at 50 keys and 1 157 ns at
1 000 in the same run). This is the number to put in front of a reviewer before
anyone adds a hashed index.

`bench_paint` prints one row per tier so a change to the paint walk shows up at
HUD scale and stress scale at the same time. *Recorded at* the `0.6.0` build of this
tree, release, in the same session as the raster rows below (MSYS2 UCRT64 GCC 16.2.0):

| tier | boxes | commands | per repaint | whole frame | scratch | ns / command |
|---|---|---|---|---|---|---|
| hud | 506 | 801 | 0.037 ms | 0.55 ms | 222 KiB | 45.7 ns |
| desktop | 1,011 | 1,601 | 0.073 ms | 1.10 ms | 452 KiB | 45.8 ns |
| large | 10,000 | 15,841 | 0.708 ms | 14.11 ms | 3,682 KiB | 44.7 ns |

`per repaint` is the paint walk alone over a tree that is already laid out.
`whole frame` is what a host pays when the page's own state moved: the diff, the
resolve, the layout and the walk together, which is the quantity a host budgets a
profile against. Its game-HUD row is a 500-node warm scene inside 1 ms p95 of
framework CPU work, and the `hud` column is that scene's fastest of fifty frames here —
0.55 ms. A percentile needs the named reference machine, so the rig reports the fastest
run and the table is read beside that caveat; nine runs of this build put the column
between 0.55 and 0.93 ms.

The per-command cost barely moves across a twenty-fold size range, which is
what "linear in the boxes it visits" looks like in a table. A lost cull, an
allocation added to a hot path, a semantic call the walk did not make before —
each of those would show up as a step between rows before the aggregate wall
time says anything. Small, medium and large realistic scenes rather than one aggregate
number is what this table is for, and that is what it is.

Redrawing the largest tier needs 3,682 KiB of scratch, which is the number a
shell sizes its memory pool against. Part of it tracks the deepest path and
part tracks the node count: the content-measurement cache carries a row per
node in the declaration, so the pool does not shrink just because the tree is
shallow. See `cf_layout` in `cf/layout.h` for what `scratch` holds.

### Turning the same stream into bytes

Listing commands is only half of a frame, and the pixels are the half a host has to get
right on its own clock. `bench_paint` hands each tier's stream to the reference renderer
as well, so the cost of the list and the cost of the bytes come off one run:

| tier | raster 1280x720 | raster 1024x720 | commands cut | ns / command |
|---|---|---|---|---|
| hud | 3.17 ms | 2.75 ms | 110 | 3 960 ns |
| desktop | 3.68 ms | 3.13 ms | 220 | 2 300 ns |
| large | 11.23 ms | 9.17 ms | 2,178 | 709 ns |

The narrower column is the same renderer on the same stream at an output the page
overflows: 110 of the HUD's 801 commands land past a 1024-wide edge and are cut before
they ever blend, so the smaller number is fewer pixels rather than a faster renderer.
What these rows are not is a budget the library claims to meet. The reference renderer
exists to be repeatable — integer edges, nearest texel, one sign per grapheme cluster, no
driver and no clock — and a host that ships a HUD puts its own rasterizer there. The
figure is published so that swap has something measured against it.

The per-command column falls as the page grows because a raster costs pixels and
a command costs its own box: the HUD's first fill is the whole window, while the
10,000-box tier spends its commands on cells a few points across. Same renderer,
same surface, six times apart per command - which is why the
per-command figure is only readable next to the tier it came from.
Nothing in this section is a failing timing assertion: the rig checks that every
command of a pass was either drawn or cut, that a frame lands on the stream its tree
declares, and leaves the milliseconds to the table.

## What a page costs, and whether it grows

Milliseconds say how long a frame takes. `bench_memory` answers the two questions
a kiosk and a text editor both have to settle before shipping: how many bytes a
screen holds, and whether a page left open accrues them.

| what is measured | bytes |
|---|---|
| one 10,000-box frame, built and painted | 6,711 KiB of arena |
| the same frame run 1,000 times | 6,711 KiB |
| 200 rounds of 40 state keys never asked before | 5 KiB held at the peak |
| the page stops asking | 0 KiB |

The rig asserts every row: the two arena figures must not move across a thousand
frames, the peak must not exceed what the live rounds asked for, and a page that
stops asking must hold nothing. State is charged to the records that are live, not
to the history of the session — a list that grows and shrinks, a selection that
moves and a wizard with a step per record all allocate under names no earlier
round used, and the bytes come back when the records do.

A state block used to be carved from a persistent arena, and growing one orphaned
the bytes it had already taken. A page left open therefore ratcheted upward and
never came back down; that is the regression this rig exists to catch.

## Where the time goes

A box has to be measured before it can be placed, and measuring is where the grid
pays. A box that states both its size is walked once per axis. A box that states
neither is walked three times: how wide its content wants to be, how narrow it can
be squeezed, then the placing itself.

Changing one decision at a time in the same 10,000-box grid shows it. These seven
rows are the oldest numbers in the file: they were taken by editing the rig at
`0.2.0`, before the second measure of a shrunk item landed, and re-taking them
means re-editing the rig rather than re-running it. Only the *ratios* carry over
to another machine.

| the same grid, but | time |
|---|---|
| both sizes left automatic (the rig) | 10.1 ms |
| width stated, height automatic | 6.3 ms |
| both stated | 3.9 ms |
| both stated, and fixed-size columns | 3.6 ms |
| 10 columns instead of 100 | 10.2 ms |
| 1,000 boxes instead of 10,000 | 0.6 ms |
| the same children in a flex column | 2.2 ms |

Doubling the column count changes nothing and quartering the boxes quarters the
time, so the cost is per box and not per column. The 3.9 ms against 2.2 ms is grid
overhead, plain and simple.

## What got faster, and how

| rig | before | after |
|---|---|---|
| flat grid, 10,000 boxes | ~300 ms | 8.0 ms |
| nested flex, 10,000 boxes | 18–20 ms | 17.5 ms, then 23.3 ms |

The grid restarted its search for a free cell at the top of the occupancy map for
every item; it now continues where it left off. The flex tree re-asked every
ancestor for a size a child had already answered; it now remembers. The "before"
column comes from the machines those fixes were made on and the "after" column from
this one, so each gap is wider than the engine actually moved. The nested-flex row
gives two numbers because the second is the price of measuring a shrunk item again:
17.5 ms is where this machine had the rig before that measure existed, and 23.3 ms
is where it stands at `0.6.0`.

## Why no number is a failing test

A shared runner's clock measures everybody else's processes too, so a CI machine
under load would fail builds for the wrong reason. The rigs assert geometry —
the boxes must still land where the specification says — and *print* timing. CI
carries the numbers into the log and a person decides whether a change moved them.

If you change the engine, run the rig and update the table in the same commit.
