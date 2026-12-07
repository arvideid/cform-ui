#!/usr/bin/env python3
"""Fail a document that disagrees with the code it describes.

A doc that drifts is worse than no doc: it is read as fact by the person it misleads.
The two places this repository has already been wrong are exactly the two this script
now refuses - a sentence naming how many functions a backend has to fill, and a header
whose name appears in no document at all - so the check is derived from the source every
run rather than remembered by a reviewer.

The documentation site is where that prose lives, and its pages are C. A page is therefore
checked as a document: the same sentence about a slot count is read whether it is written in
markdown or inside a string literal, and a link a page hands a reader has to be a file the
repository still has.

Five rules, each printed as a sentence a stranger can act on:

  the numbers    the count of `cf_backend`'s slots and CF_BACKEND_ABI_VERSION, as stated
                 anywhere in the markdown the repository keeps or in the site's prose
  the links      every relative link a markdown file carries points at something, and every
                 repository path a page links to is still in the tree
  the coverage   every public header is named by at least one piece of prose
  the mirror     every page the text mirror links to is one the deploy publishes
  the pages      the site's prose agrees with the headers it lists, its route table agrees
                 with its navigation table, every control the widget layer exports is written
                 up on a page, and no page states a colour, a length or a radius
                 that tokens.h has not been asked to own
"""

# the one header parser; a second opinion on what a header exports is drift
import api_surface
import pathlib
import re
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))


ROOT = pathlib.Path(__file__).resolve().parent.parent
INCLUDE = ROOT / "include" / "cf"
DOCS = ROOT / "docs"
SITE = ROOT / "examples" / "site"
SHELL = ROOT / "examples" / "web" / "site_shell.html"
WIDGETS = INCLUDE / "widget.h"
NAV = SITE / "nav.h"
RELEASE_JOB = ROOT / ".github" / "workflows" / "release.yml"
PAGES_TOOL = ROOT / "tools" / "site_pages.py"

PROSE = [ROOT / "README.md"] + sorted(DOCS.glob("*.md"))

# The site's pages hold the words a reader used to find in docs/. A C file is prose here the
# same way markdown is, and so are the two places its rows and its noscript paragraph are
# spelled out, because a count stated in a navigation table is a count a reader believes.
VOICES = PROSE + sorted(SITE.glob("page_*.c")) + [NAV, SHELL]

# The body of one string literal, so a C page is read for what it displays rather than for
# the code around it. A literal continued on the next line is joined back first: one sentence
# to a reader, two lines to a scan, which is how a stale count survived in a page this check
# used to pass.
DQ = re.compile(r'"((?:[^"\\]|\\.)*)"')

errors = []


def fail(where, message):
    errors.append(f"{where}: {message}")


# ---------------------------------------------------------------- the numbers

SLOT = re.compile(
    r"^\s*[A-Za-z_][A-Za-z0-9_ \*]*\(\s*\*\s*([a-z_]+)\s*\)\s*\(", re.M)
ABI = re.compile(r"#define\s+CF_BACKEND_ABI_VERSION\s+(\d+)u?")

# Every number in a header between these two markers counts as a claim about the
# struct's slots; anything else in the file is documentation prose.
STRUCT = re.compile(r"typedef struct cf_backend \{(.*?)\n\} cf_backend;", re.S)

# Counted up to twenty: a sentence about a struct with more than a dozen slots is
# unlikely, and the day it happens is the day this table has to grow with it.
WORD_NUMBERS = {
    "two": 2, "three": 3, "four": 4, "five": 5, "six": 6, "seven": 7, "eight": 8,
    "nine": 9, "ten": 10, "eleven": 11, "twelve": 12, "thirteen": 13,
    "fourteen": 14, "fifteen": 15, "sixteen": 16, "seventeen": 17, "eighteen": 18,
    "nineteen": 19, "twenty": 20,
}

NUMBER_WORD = {number: word for word, number in WORD_NUMBERS.items()}

# "ten functions", "8 slots", "ABI 11", "CF_BACKEND_ABI_VERSION is 11" - the shapes a
# stale sentence takes. Both the spoken count and the macro's own number are claims: a
# document that quotes the constant by name still states a number a reader believes.
FUNCTION_CLAIM = re.compile(
    r"\b(" + "|".join(WORD_NUMBERS) + r"|\d+)\s+(?:public\s+|backend\s+)?(functions?|slots?)\b")
ABI_CLAIM = re.compile(r"\bABI\s+(\d+)\b")
ABI_MACRO_CLAIM = re.compile(
    r"CF_BACKEND_ABI_VERSION`?\s+(?:is|=|equals)\s+(\d+)\b")


def backend_facts():
    """(slot names in declaration order, the ABI number) read from the header."""
    text = (INCLUDE / "backend.h").read_text(encoding="utf-8")

    body = STRUCT.search(text)
    if body is None:
        fail("include/cf/backend.h", "no cf_backend struct to count slots in")
        return [], 0

    slots = [name for name in SLOT.findall(body.group(1))]
    version = ABI.search(text)

    if version is None:
        fail("include/cf/backend.h",
             "no CF_BACKEND_ABI_VERSION to compare documents with")
        return slots, 0

    return slots, int(version.group(1))


def claims(path):
    """(line, text) pairs a number can be claimed on.

    Markdown and the mirror's HTML are read a paragraph at a time. A sentence that wraps at
    column eighty in the file is still one sentence to a reader, so a scan that stopped at the
    line break could never see "eleven" and its noun on opposite sides of it - which is how a
    stale count lived in the noscript paragraph this check claimed to cover.

    A C page says what its string literals say - its code is another file's business and its
    comments are addressed to whoever edits it next - and a run of literals split across source
    lines is joined back into the one sentence a reader is shown. The line reported is where
    that sentence starts.
    """
    lines = path.read_text(encoding="utf-8").splitlines()

    if path.suffix not in (".c", ".h"):
        rows = []
        paragraph = []
        start = 0

        for number, line in enumerate(lines, 1):
            if line.strip():
                if not paragraph:
                    start = number
                paragraph.append(line)
                continue

            if paragraph:
                rows.append((start, " ".join(" ".join(paragraph).split())))
                paragraph = []

        if paragraph:
            rows.append((start, " ".join(" ".join(paragraph).split())))

        return rows

    rows = []

    for number, line in enumerate(lines, 1):
        stripped = line.strip()

        if rows and rows[-1][1].rstrip().endswith('"') and stripped.startswith('"'):
            rows[-1][1] += " " + stripped
            continue

        rows.append([number, line])

    return [(number, " ".join(DQ.findall(row))) for number, row in rows]


def check_numbers(slots, abi):
    count = len(slots)
    honest = NUMBER_WORD.get(count, str(count))

    for path in VOICES:
        if not path.exists():
            continue

        for number, line in claims(path):
            where = f"{path.relative_to(ROOT)}:{number}"

            for claim in FUNCTION_CLAIM.finditer(line):
                stated = claim.group(1)
                stated = WORD_NUMBERS.get(stated.lower(), None) or int(stated)

                if stated != count:
                    fail(where, f"says a backend fills {claim.group(1)} {claim.group(2)}; "
                         f"the header declares {honest} ({', '.join(slots)})")

            for claim in ABI_CLAIM.finditer(line):
                if int(claim.group(1)) != abi:
                    fail(where, f"says the backend contract is at ABI {claim.group(1)}; "
                         f"the header says {abi}")

            for claim in ABI_MACRO_CLAIM.finditer(line):
                if int(claim.group(1)) != abi:
                    fail(where, f"says CF_BACKEND_ABI_VERSION is {claim.group(1)}; "
                         f"the header says {abi}")


# ---------------------------------------------------------------- the links

LINK = re.compile(r"\[[^\]]*\]\(([^)\s]+)")

# A page sends a reader to the repository through one macro, so one pattern covers every
# link out of the canvas - and a path that no longer exists is a 404 on a page nobody will
# recompile until someone complains.
BLOB = re.compile(r'SITE_BLOB\s+"([^"]+)"')


def check_blob_links():
    for path in sorted(SITE.glob("page_*.c")) + [NAV]:
        if not path.exists():
            continue

        for number, line in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
            for target in BLOB.findall(line):
                if not (ROOT / target).exists():
                    fail(f"{path.relative_to(ROOT)}:{number}",
                         f"links to {target}, which is not in the tree")


def check_links():
    for path in PROSE + [SHELL]:
        if not path.exists():
            continue

        for number, line in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
            for target in LINK.findall(line):
                if target.startswith(("http://", "https://", "#", "mailto:")):
                    continue

                # A document links to a file in the tree or to a page of the site it
                # is published on. The site's own pages are generated at deploy time,
                # so only a path into the repository can be checked from here.
                if "://" in target or target.startswith("/"):
                    continue

                resolved = (path.parent / target.split("#")[0]).resolve()

                if not resolved.exists():
                    fail(f"{path.relative_to(ROOT)}:{number}",
                         f"links to {target}, which is not in the tree")


# ------------------------------------------------------------- header coverage

def check_headers(slots):
    """Every public header named by at least one piece of prose.

    cf.h is the umbrella and names nothing a document has to explain, so it is
    exempt by statement rather than by silence.
    """
    said = "\n".join(path.read_text(encoding="utf-8")
                     for path in VOICES if path.exists())
    said += str(slots)

    for header in sorted(INCLUDE.glob("*.h")):
        if header.name == "cf.h":
            continue

        if header.name not in said:
            fail("docs", f"no prose names {header.name}; a header nobody describes "
                 "is a header a reader cannot find")


# ---------------------------------------------------------------- the site

# The literals a page has no business stating. Percentages and `auto` are structural -
# "fill the column" is not a tone, a radius or a rhythm - so they are not in this set.
PALETTE = re.compile(r"\bcf_rgb\s*\(|\bcf_color\s*\(|#[0-9a-fA-F]{3,8}\b")
MEASURE = re.compile(r"\bCF_(?:PT|PX|FR)\s*\(\s*[1-9]")

# A character or string literal in C: text a page displays rather than a value it lays
# out with, so it is removed before the literal search runs.
STRING_LITERAL = re.compile(r"\"(?:[^\"\\]|\\.)*\"|'(?:[^'\\]|\\.)*'")

# A call site may still name zero: it is how "no border on this edge" is written, and it
# carries no value that belongs to tokens.h.


def code_only(line):
    """A source line with its string literals blanked.

    A code panel's content is prose about another file: the install commands a page
    quotes are allowed to name a length or a tone because nothing there is a value the
    site's layout reads. Only the page's own code is held to tokens.h.
    """
    return STRING_LITERAL.sub("", line)


def check_pages():
    for path in sorted(SITE.glob("page_*.c")):
        for number, line in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
            stripped = line.strip()

            if stripped.startswith(("*", "/*", "//")):
                continue

            code = code_only(line.split("*/")[0] if "*/" in line else line)
            where = f"{path.relative_to(ROOT)}:{number}"

            if PALETTE.search(code):
                fail(where, "states a colour in a page; tokens.h owns the tones "
                            f"and cf_theme owns the values: {code.strip()}")

            if MEASURE.search(code):
                fail(where, "states a length in a page; tokens.h owns the rhythm "
                            f"and style.h owns the units: {code.strip()}")


TABLE_ROW = re.compile(r'"((?:cf_[a-z0-9_]+)|(?:CF_[A-Z0-9_]+))"')


def stated_names():
    """Every name a public header states at all.

    Read with the parser the version gate uses, so a page cannot pass a drift check by
    disagreeing with the check that guards the version.
    """
    stated = set()

    for header in sorted(INCLUDE.glob("*.h")):
        stated |= {name for _, name, _ in api_surface.surface_of(header)}

    return stated


def check_widget_pages():
    """The component pages are the widget layer's reference, so they agree both ways.

    The site used to carry one table of every exported symbol, and this check compared that
    table with the headers. The table is gone and the two ways it could be wrong are not: a
    page that names a function no header states is read as fact by the person it misleads, and
    a control the layer exports with no page is one a reader is never told exists. The file named
    for the function is where that is looked for, and a page that documents two controls together
    is looked for by the call instead. A type's name is not a control, and a scan broad enough to
    catch `cf_node (*fn)(void)` takes it too - which would ask for a page for every struct in the
    API.
    """
    pages = sorted(SITE.glob("page_*.c"))

    if not pages:
        fail("examples/site", "no page to read the widget layer's reference from")
        return

    stated = stated_names()
    widgets = {name for kind, name, _ in api_surface.surface_of(WIDGETS)
               if kind in ("func", "macro-fn")}

    for name in sorted(widgets):
        page = SITE / f"page_{name[3:] if name.startswith('cf_') else name}.c"

        if not page.exists():
            # Two controls that only mean something next to each other are one page: a viewport
            # that clips and the list that builds the rows to clip into it differ in what they
            # declare per frame, and a reader sees that difference in one preview rather than in
            # two files that look alike. The call, not the sentence, is what is asked for: a page
            # that only names the control in prose has not shown anyone how to use it.
            called = rf"\b{re.escape(name)}\s*\("
            host = next((other for other in pages
                         if re.search(called, other.read_text(encoding="utf-8"))), None)

            if host is None:
                fail("include/cf/widget.h", f"{name} is a control the layer exports and no page "
                     "is written for it")
            continue

        if not re.search(rf"\b{re.escape(name)}\b", page.read_text(encoding="utf-8")):
            fail(f"{page.relative_to(ROOT)}", f"{name} is exported by widget.h and the page "
                 "named for it never states it")

    for path in pages:
        for name in TABLE_ROW.findall(path.read_text(encoding="utf-8")):
            if name not in stated:
                fail(f"{path.relative_to(ROOT)}", f"names {name}, which no header states any "
                     "more")


def check_routes():
    """One navigation table, spelled twice on purpose, checked to agree.

    A canvas paints headings and a host reads none, so the shell HTML carries the same
    routes with the words a tab strip and a link preview need. That duplication is only
    safe while something compares them.
    """
    if not SHELL.exists():
        fail("examples/web/site_shell.html",
             "the page a browser opens is not here")
        return

    table = NAV.read_text(encoding="utf-8")
    shell = SHELL.read_text(encoding="utf-8")

    # A row spells its address either as the prefix beside a slug or as a whole route of
    # its own, and the prefix line is a definition rather than a page.
    prefix = re.search(r'#define\s+SITE_PREFIX\s+"([^"]+)"', table)
    prefix = prefix.group(1) if prefix else "/docs/"

    absolute = {
        prefix + slug for slug in re.findall(r'SITE_PREFIX\s*"([a-z0-9-]+)"', table)}
    absolute |= {route for route in re.findall(r'"(/[a-z0-9][a-z0-9/-]*)"', table)
                 if route != prefix}

    mapped = set(re.findall(r"'(/[^']+)':\s*\{", shell))

    for route in sorted(absolute - mapped):
        fail("examples/web/site_shell.html", f"the navigation table reaches {route} and "
             "no title is stamped for it")

    for route in sorted(mapped - absolute):
        fail("examples/web/site_shell.html", f"it stamps a title for {route}, which no "
             "navigation row reaches")


# The text mirror, spelled in two files: the list a browser without WebGL is handed, and
# the copy step that puts those files where the list says they are. The name is read with
# its slashes, because the mistake this rule exists for is a link that keeps the
# repository's own `docs/` prefix - a pattern that stopped at a slash would let it pass.
MIRROR_LINK = re.compile(r"repo-docs/([A-Za-z0-9_./-]+\.md)\b")
MIRROR_COPY = re.compile(r"^\s*cp (\S+) public/repo-docs/$", re.M)


def mirror_published():
    """The names the release job copies into the bundle's flat text mirror."""
    if not RELEASE_JOB.exists():
        fail(".github/workflows/release.yml",
             "no deploy to read the mirror's copy step from")
        return set()

    names = set()

    for pattern in MIRROR_COPY.findall(RELEASE_JOB.read_text(encoding="utf-8")):
        if "*" in pattern:
            # `docs/*.md` publishes each document under its own name, not under `docs/`:
            # the mirror is flat, and a reader's link is the whole path.
            names |= {one.name for one in (
                ROOT / pattern.split("*")[0]).glob("*.md")}
        else:
            names.add(pathlib.Path(pattern).name)

    return names


def check_mirror():
    """Every page the mirror promises is a page the deploy publishes.

    A canvas is not crawled, not searchable and not drawn without WebGL2, so the shell
    carries a plain list of links to the repository's own markdown and the release job
    copies those files under `repo-docs/`. The list and the copy step live in different
    files, so a name that appears in only one of them is a reader following a link into a
    404 - the one mitigation the site makes for being a drawing, quietly missing.
    """
    published = mirror_published()

    for path in (SHELL, PAGES_TOOL):
        if not path.exists():
            continue

        for number, line in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
            for name in MIRROR_LINK.findall(line):
                if name not in published:
                    fail(f"{path.relative_to(ROOT)}:{number}",
                         f"links repo-docs/{name}, which the release job does not copy")


def main():
    slots, abi = backend_facts()

    check_numbers(slots, abi)
    check_links()
    check_blob_links()
    check_headers(slots)
    check_pages()
    check_widget_pages()
    check_routes()
    check_mirror()

    if errors:
        print(f"docs drift: {len(errors)} problem(s)\n")

        for error in errors:
            print(f"  {error}")

        print("\nA document that disagrees with the header it describes is the bug; "
              "the header is the truth.")
        return 1

    print(f"docs drift: clear - a backend fills {NUMBER_WORD.get(len(slots), len(slots))} slots, "
          f"the contract is at "
          f"ABI {abi}, every document link lands, every mirrored page is published, every "
          "header is named, every control has a page, and no page "
          "states a value tokens.h does not own")
    return 0


if __name__ == "__main__":
    sys.exit(main())
