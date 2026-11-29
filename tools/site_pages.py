#!/usr/bin/env python3
"""The parts of the site a canvas cannot be, generated at deploy time.

The documentation site is drawn: text a person reads lives in WebGL commands, which a
crawler cannot index, a browser cannot search with `Ctrl-F`, and a screen reader cannot
walk. That trade is made deliberately and argued for on the site's own maintenance page -
the price is paid here, in the three files a text browser can still open.

  releases/index.html   every published version, its date, its backend ABI number and
                        the features its commits name, read out of releases.json
  repo-docs/index.html  every page the site holds, listed from its navigation table with
                        the address that reaches it, beside the markdown the repository
                        still keeps - so the site has a shape a crawler can be sent to
  sitemap.xml           the URLs that exist as URLs. A route inside a canvas is not a
                        URL, so it is not here; the pages a hash reaches are listed once,
                        as the page that carries them

Nothing in it is committed. A generated file in the tree is a file that disagrees with
its generator, and the release notes already prove that pattern does not survive contact
with a second release.

    python3 tools/site_pages.py --bundle public --site-url https://example.dev/cform-ui/
"""

import argparse
import html
import json
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent

# The documents the repository still keeps as markdown, in the order a reader wants them.
# The prose that used to sit beside them lives on the site now, and is listed from the
# navigation table rather than from a file that would have to be kept in step with it.
DOC_ORDER = [
    "README.md",
    "bench.md",
]

HEADING = re.compile(r"^# +(.+)$", re.M)

NAV = ROOT / "examples" / "site" / "nav.h"

# One row of the site's navigation table: the page's words, the address that reaches it and
# the line the sidebar shows under it. Parsed rather than copied, because the row a page
# adds to reach itself is the row this index has to know about without a second edit.
NAV_ROW = re.compile(
    r'\{SITE_GROUP_(\w+),\s*"([^"]+)",\s*(?:SITE_PREFIX\s+)?"([^"]+)",\s*\n?\s*"([^"]+)"')


def page(title, description, base, body):
    """One HTML document, styled by nothing and readable everywhere."""
    return f"""<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>{html.escape(title)}</title>
<meta name="description" content="{html.escape(description)}">
<base href="{html.escape(base)}">
<style>
body {{ max-width: 46rem; margin: 3rem auto; padding: 0 1.25rem;
        font: 16px/1.6 ui-sans-serif, system-ui, sans-serif; color: #1f2328; }}
h1 {{ font-size: 1.9rem; margin-bottom: .25rem; }}
nav a, a {{ color: #1f2328; }}
small {{ color: #57606a; }}
ul {{ padding-left: 1.1rem; }}
li {{ margin: .2rem 0; }}
</style>
</head>
<body>
{body}
</body>
</html>
"""


def releases_page(releases, base):
    """Every version, newest first, as text."""
    rows = []

    for entry in releases:
        tag = entry.get("tag") or f"v{entry['version']}"
        link = entry.get(
            "url") or f"https://github.com/arvideid/cform-ui/releases/tag/{tag}"
        marks = []

        if entry.get("prerelease"):
            marks.append("prerelease")
        if entry.get("abi"):
            marks.append(f"backend ABI {entry['abi']}")
        if entry.get("date"):
            marks.append(entry["date"])

        # Each mark is escaped on its own and the separator is markup rather than text,
        # so the join does not arrive in the page as &amp;middot;.
        stamped = " &middot; ".join(html.escape(one) for one in marks)

        rows.append(
            f"<h2><a href=\"{html.escape(link)}\">{html.escape(tag)}</a></h2>")
        rows.append(f"<p><small>{stamped}</small></p>")

        highlights = entry.get("highlights") or []
        if highlights:
            rows.append("<ul>")
            rows += [f"<li>{html.escape(one)}</li>" for one in highlights]
            rows.append("</ul>")

    body = "\n".join(rows) or "<p>No version has been published yet.</p>"

    return page(
        "cform-ui - releases",
        "Every published version of the cform-ui C UI framework, with its date, its "
        "backend ABI number and what it brought.",
        base,
        "<p><a href=\"./\"><strong>cform-ui</strong></a> <small>documentation</small></p>\n"
        "<h1>Releases</h1>\n<p><small>The numbers mean what "
        "<a href=\"#/docs/versioning\">the site's versioning page</a> says they mean. "
        "This page is text; the site you land on is drawn.</small></p>\n" + body,
    )


def nav_pages():
    """(route, label, description) for every row the site's table holds."""
    if not NAV.exists():
        return []

    prefix = re.search(r'#define\s+SITE_PREFIX\s+"([^"]+)"',
                       NAV.read_text(encoding="utf-8"))
    prefix = prefix.group(1) if prefix else "/docs/"
    rows = []

    for _, label, route, description in NAV_ROW.findall(NAV.read_text(encoding="utf-8")):
        rows.append((route if route.startswith("/")
                    else prefix + route, label, description))

    return rows


def heading_of(path):
    """The document's own H1, so the list restates nothing it links to."""
    text = path.read_text(encoding="utf-8", errors="replace")
    match = HEADING.search(text)

    return match.group(1).strip() if match else path.stem


def docs_page(documents, base):
    """The site's own pages as a list, beside the markdown mirrors that remain."""
    rows = []

    for route, label, description in nav_pages():
        rows.append(
            f"<li><a href=\"#{html.escape(route)}\">{html.escape(label)}</a> "
            f"&mdash; {html.escape(description)}</li>"
        )

    for document in documents:
        name = document.name
        rows.append(
            f"<li><a href=\"repo-docs/{html.escape(name)}\">{html.escape(name)}</a> "
            f"&mdash; {html.escape(heading_of(document))}</li>"
        )

    return page(
        "cform-ui - documentation in text",
        "The cform-ui documentation site listed as text, page by page, beside the "
        "benchmarks and the quickstart the repository keeps as markdown.",
        base,
        "<p><a href=\"./\"><strong>cform-ui</strong></a> <small>documentation</small></p>\n"
        "<h1>The documents, as text</h1>\n"
        "<p><small>The site is drawn in cform itself, which is the point and also the "
        "limit: a canvas is not selectable, searchable or crawled. The pages it holds are "
        "listed below, each at the address the site routes it to; the two documents the "
        "repository keeps as markdown are linked as files.</small></p>\n"
        "<ul>\n" + "\n".join(rows) + "\n</ul>",
    )


def sitemap(documents, base):
    """The URLs that exist as URLs.

    A route inside the drawn page is a hash, and a hash is not a page a crawler can be
    sent to, so the site's own navigation is not listed - the one document that carries
    it is.
    """
    urls = ["", "releases/", "repo-docs/", "playground/gallery.html"]
    urls += [f"repo-docs/{document.name}" for document in documents]

    entries = "\n".join(
        f"  <url>\n    <loc>{html.escape(base.rstrip('/') + '/' + one)}</loc>\n  </url>"
        for one in urls
    )

    return ("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
            "<urlset xmlns=\"http://www.sitemaps.org/schemas/sitemap/0.9\">\n"
            f"{entries}\n"
            "</urlset>\n")


def ordered(bundle):
    """The mirrors that arrived, in the order a reader wants them, extras after."""
    present = sorted(bundle.glob("*.md"))
    ranked = [one for name in DOC_ORDER for one in present if one.name == name]

    return ranked + [one for one in present if one.name not in DOC_ORDER]


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--bundle", default="public",
                        help="the Pages bundle the workflow assembled")
    parser.add_argument("--releases", default=None,
                        help="releases.json; <bundle>/releases.json by default")
    parser.add_argument("--site-url", default="https://arvideid.github.io/cform-ui/",
                        help="the address the bundle will be served from")
    arguments = parser.parse_args()

    bundle = pathlib.Path(arguments.bundle)
    mirror = bundle / "repo-docs"

    if not bundle.is_dir():
        print(f"site pages: no bundle at {bundle}", file=sys.stderr)
        return 1

    base = arguments.site_url if arguments.site_url.endswith(
        "/") else arguments.site_url + "/"
    index = pathlib.Path(
        arguments.releases) if arguments.releases else bundle / "releases.json"

    # An absent or unreadable index is a page that says so rather than a deploy that
    # stopped: the release notes are already published at this point, and a missing
    # text mirror is a worse outcome than an empty one.
    try:
        releases = json.loads(index.read_text(encoding="utf-8"))
    except (OSError, ValueError) as error:
        print(
            f"site pages: {index}: {error}; publishing an empty release list", file=sys.stderr)
        releases = []

    documents = ordered(mirror) if mirror.is_dir() else []

    if documents:
        (mirror / "index.html").write_text(docs_page(documents, base), encoding="utf-8",
                                           newline="\n")
    else:
        print("site pages: no markdown under repo-docs/, so no text index",
              file=sys.stderr)

    (bundle / "releases").mkdir(parents=True, exist_ok=True)
    (bundle / "releases" / "index.html").write_text(releases_page(releases, base),
                                                    encoding="utf-8", newline="\n")
    urls = sitemap(documents, base)
    (bundle / "sitemap.xml").write_text(urls, encoding="utf-8", newline="\n")

    # Counted as the entries a crawler is sent to, not as the lines that carry them:
    # each URL is three lines, and a deploy log that overstates by three is a number a
    # reader cannot check against the file.
    print(f"site pages: {len(releases)} release rows, {len(documents)} document mirrors, "
          f"{urls.count('<loc>')} sitemap URLs")
    return 0


if __name__ == "__main__":
    sys.exit(main())
