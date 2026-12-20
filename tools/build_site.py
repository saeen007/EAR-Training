#!/usr/bin/env python3
"""Rebuild the EAR TRAINING website in docs/ (served by GitHub Pages).

- Stamps the version from app/version.h into every element marked data-version
  (docs/*.html and sim/page.html), so the site, emulator and firmware agree.
- Rebuilds the browser emulator from the current firmware code (sim/build.sh)
  and copies it to docs/emulator/.
- Renders CHANGELOG.md to docs/changelog.html.

The how-to video is separate (tools/video/make_video.sh), because it only
needs remaking when the screens or controls change.
"""
import html, pathlib, re, shutil, subprocess, sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
DOCS = ROOT / "docs"


def version():
    m = re.search(r'EAR_TRAINING_VERSION\s+"([^"]+)"', (ROOT / "app" / "version.h").read_text())
    if not m: sys.exit("no EAR_TRAINING_VERSION in app/version.h")
    return "V" + m.group(1)


def stamp(path, ver):
    text = path.read_text()
    new = re.sub(r'(<[^>]*\bdata-version\b[^>]*>)[^<]*(<)', lambda m: m.group(1) + ver + m.group(2), text)
    if new != text: path.write_text(new)


def inline(md):
    out = html.escape(md, quote=False)
    out = re.sub(r"`([^`]+)`", r"<code>\1</code>", out)
    out = re.sub(r"\*\*([^*]+)\*\*", r"<b>\1</b>", out)
    out = re.sub(r"\[([^\]]+)\]\(([^)]+)\)", r'<a href="\2">\1</a>', out)
    return out


def changelog_html(md):
    """Enough Markdown for CHANGELOG.md: headings, paragraphs, bullet lists."""
    md = md[md.index("\n## "):] if "\n## " in md else md   # the page has its own title and intro
    out, para, items = [], [], []
    def flush():
        if para: out.append("<p>" + inline(" ".join(para)) + "</p>"); para.clear()
        if items: out.append("<ul>" + "".join("<li>" + inline(i) + "</li>" for i in items) + "</ul>"); items.clear()
    for line in md.splitlines():
        if line.startswith("# "): flush(); continue          # page has its own title
        if line.startswith("### "):
            flush(); out.append(f"<h3>{inline(line[4:].strip())}</h3>"); continue
        if line.startswith("## "):
            flush(); title = line[3:].strip()
            anchor = re.sub(r"[^a-z0-9]+", "-", title.lower()).strip("-")
            out.append(f'<h2 id="{anchor}">{inline(title)}</h2>'); continue
        if line.startswith("- "): para and flush(); items.append(line[2:].strip()); continue
        if line.startswith("  ") and items: items[-1] += " " + line.strip(); continue
        if not line.strip(): flush(); continue
        items and flush(); para.append(line.strip())
    flush()
    return "\n".join(out)


def main():
    ver = version()
    for page in list(DOCS.glob("*.html")) + [ROOT / "sim" / "page.html", ROOT / "tools" / "cheatsheet.html"]:
        if page.name != "changelog.html": stamp(page, ver)
    # emulator
    subprocess.run(["sh", "build.sh"], cwd=ROOT / "sim", check=True)
    (DOCS / "emulator").mkdir(exist_ok=True)
    shutil.copyfile(ROOT / "sim" / "index.html", DOCS / "emulator" / "index.html")
    (ROOT / "sim" / "timbre.wasm").unlink(missing_ok=True)
    # changelog page, from the manual's frame
    frame = (DOCS / "manual.html").read_text()
    head = frame[:frame.index('<div class="wrap manual">')]
    head = head.replace("<title>Manual · ", "<title>Changelog · ").replace(' aria-current="page"', "")
    head = head.replace('<a href="changelog.html">Changelog</a>', '<a href="changelog.html" aria-current="page">Changelog</a>')
    foot = frame[frame.index("<footer>"):]
    body = changelog_html((ROOT / "CHANGELOG.md").read_text())
    page = (head + '<div class="wrap read prose" style="padding-top:40px;padding-bottom:80px">\n'
            '<p class="kicker">Changelog</p>\n<h1 style="font-size:clamp(36px,5vw,54px)">What changed</h1>\n'
            '<p class="lead">Every version, newest first. The FM-1 shows its version on the settings screen (GLO).</p>\n'
            + body + "\n</div>\n" + foot)
    (DOCS / "changelog.html").write_text(page)
    cheatsheet_pdf()
    print(f"Site built for {ver}: docs/ (emulator, changelog, cheat sheet, version stamped)")


def cheatsheet_pdf():
    """Print tools/cheatsheet.html to docs/cheatsheet.pdf with headless Chrome (Playwright)."""
    try:
        from playwright.sync_api import sync_playwright
    except ImportError:
        print("  cheat sheet: Playwright not installed, docs/cheatsheet.pdf left as it was"); return
    with sync_playwright() as p:
        chrome = shutil.which("google-chrome") or shutil.which("chromium")
        b = p.chromium.launch(**({"executable_path": chrome} if chrome else {}))
        pg = b.new_page()
        pg.goto((ROOT / "tools" / "cheatsheet.html").as_uri())
        pg.pdf(path=str(DOCS / "cheatsheet.pdf"), prefer_css_page_size=True, print_background=True)
        b.close()


if __name__ == "__main__":
    main()
