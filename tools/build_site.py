"""Assemble the Pages artifact from the same firmware, web engine and demo as the local build."""
import hashlib
import shutil
import struct
import subprocess
import sys
from string import Template
from zipfile import ZIP_DEFLATED, ZipFile, ZipInfo

from PIL import Image, ImageDraw, ImageFont

from build_fm1 import PIN, PRODUCT, ROOT, UP

SITE = ROOT / "site"
BUILD = ROOT / "build"
OUT = BUILD / "site"
PAGES = {"emu": "Emulator", "install": "Installer", "sets": "Sets", "manual": "Manual", "cheatsheet": "Cheat sheet"}


def navigation(root, current):
    links = []
    for path, label in PAGES.items():
        active = ' aria-current="page"' if path == current else ""
        links.append(f'<a href="{root}{path}/"{active}>{label}</a>')
    return '<nav class="site-nav" aria-label="Main navigation">' + " ".join(links) + "</nav>"


def render_page(title, root, path, content, stylesheet=None):
    layout = Template((SITE / "layout.html").read_text())
    extra = '\n  <link rel="stylesheet" href="style.css">' if path == "emu" else ""
    return layout.substitute(title=title, root=root, stylesheet=stylesheet or root+"site.css",
                             extra_styles=extra, navigation=navigation(root, path), content=content)


def emulator(root, stylesheet=None):
    content = Template((ROOT / "web/index.html").read_text()).substitute(root=root)
    return render_page("JAM-1 · Browser emulator", root, "emu", content, stylesheet)


def standalone():
    target = BUILD / "web"
    shutil.copyfile(SITE / "site.css", target / "site.css")
    shutil.copytree(SITE / "fonts", target / "fonts", dirs_exist_ok=True)
    (target / "index.html").write_text(emulator("https://yasuyuky.github.io/jam-1/", "site.css"))


def take_plot(file, name, size, left, top, font_size):
    # All JAM1 versions start with a 72-byte header and four 15-byte bar snapshots for take A.
    count = struct.unpack_from("<H", file, 132)[0]
    events = struct.iter_unpack("<HHBBBB", file[134:134 + 8 * count])
    lanes = [("KEYS", "#f4d557", []), ("BASS", "#79d7c6", []),
             ("DRUMS", "#e6653d", []), ("HATS", "#d29ad8", [])]
    for tick, duration, part, pitch, _, _ in events:
        if part in (0, 1, 2):
            lane = {2: 0, 1: 1, 0: 3 if pitch in (42, 46) else 2}[part]
            lanes[lane][2].append((tick, duration, pitch))

    image = Image.new("RGB", size, "#20231b")
    draw = ImageDraw.Draw(image)
    font = ImageFont.truetype(str(UP / "assets/fonts/BarlowSemiCondensed-Medium.ttf"), font_size)
    bar_width = (size[0] - left - 24) / 4
    height = (size[1] - top - 22) / 4
    for bar in range(4):
        x = left + bar * bar_width
        draw.text((x + bar_width / 2, top / 2), str(bar + 1), font=font, fill="#f8f5ee", anchor="mm")
        draw.line((x, top, x, top + 4 * height), fill="#a5a79a", width=2)
    for row, (label, color, notes) in enumerate(lanes):
        y = top + row * height
        draw.line((left, y, left + 4 * bar_width, y), fill="#808478")
        draw.text((19, y + height / 2), label, font=font, fill="#f8f5ee", anchor="lm")
        pitches = [note[2] for note in notes]
        if not pitches:
            continue
        low, high = min(pitches), max(pitches)
        for tick, duration, pitch in notes:
            x = left + tick * bar_width / 384
            pos = (high - pitch) / (high - low) if high > low else .5
            note_y = y + 19 + pos * (height - 48)
            end = min(left + 4 * bar_width, x + max(5, duration * bar_width / 384 - 2))
            draw.rectangle((x, note_y, end, note_y + 9), fill=color)
    draw.line((left, top + 4 * height, left + 4 * bar_width, top + 4 * height), fill="#808478")
    image.save(OUT / name)


def add_source(archive, path, name):
    info = ZipInfo.from_file(path, name)
    # ZIP timestamps have no time zone. Future mtimes after extraction confuse make.
    info.date_time = (1980, 1, 1, 0, 0, 0)
    info.compress_type = ZIP_DEFLATED
    archive.writestr(info, path.read_bytes())


def source_archive(destination):
    # Ship build inputs, including the pinned platform, without publishing checkout metadata or local sets.
    with ZipFile(destination, "w", ZIP_DEFLATED) as archive:
        for pattern in ("LICENSE", "README.md", "Makefile", "src/*.[ch]", "fm1/*.inc", "fm1/*.patch",
                        "web/*.c", "web/*.mjs", "web/*.html", "web/*.css", "tools/build_*.py",
                        "tools/host.c", "tools/export-midi.mjs", "tests/*.py", "tests/*.mjs",
                        "site/*.html", "site/*.css", "site/*.mjs", "site/AC79-SDK-LICENSE.txt",
                        "site/fonts/*.woff2", "site/fonts/OFL.txt"):
            for path in sorted(ROOT.glob(pattern)):
                add_source(archive, path, "jam-1/" + path.relative_to(ROOT).as_posix())
        files = subprocess.check_output(
            ["git", "-C", UP, "ls-files", "--", "firmware", "host", "tools", "assets",
             "web/fm1ota.js", "web/fm1pkg.js", "LICENSE", "LICENSING.md", "BUILDING.md"], text=True)
        for name in files.splitlines():
            add_source(archive, UP / name, "fm1-dub/" + name)


def main():
    revision = subprocess.check_output(["git", "-C", UP, "rev-parse", "HEAD"], text=True).strip()
    if revision != PIN:
        raise SystemExit("Cannot package the site with an unexpected FM-1 platform revision")
    if OUT.exists():
        shutil.rmtree(OUT)
    downloads = OUT / "downloads"
    downloads.mkdir(parents=True)
    pkg = BUILD / "jam-1.fwsc"
    digest = hashlib.sha256(pkg.read_bytes()).hexdigest()
    shutil.copyfile(pkg, downloads / pkg.name)
    for suffix in ("jam1", "mid"):
        name = "evening-jam." + suffix
        shutil.copyfile(BUILD / "demo" / name, downloads / name)
    demo = (downloads / "evening-jam.jam1").read_bytes()
    take_plot(demo, "evening-jam.png", (1280, 520), left=175, top=70, font_size=33)
    take_plot(demo, "evening-jam-small.png", (720, 380), left=112, top=44, font_size=28)
    source_archive(downloads / "jam-1-source.zip")

    shutil.copyfile(SITE / "site.css", OUT / "site.css")
    shutil.copytree(SITE / "fonts", OUT / "fonts")
    for path, label in {"": "JAM-1", **PAGES}.items():
        target = OUT / path
        target.mkdir(exist_ok=True)
        if path == "emu":
            for name in ["jam.wasm", "style.css", *(f.name for f in (ROOT / "web").glob("*.mjs"))]:
                shutil.copyfile(BUILD / "web" / name, target / name)
            html = emulator("../")
        else:
            root = "../" if path else "./"
            content = Template((SITE / ((path or "home") + ".html")).read_text())
            html = render_page(f"{label} · JAM-1" if path else "JAM-1 · M-VAVE FM-1", root, path,
                               content.substitute(product=PRODUCT, sha256=digest))
        (target / "index.html").write_text(html)
    for name in ("fm1ota.js", "fm1pkg.js"):
        shutil.copyfile(UP / "web" / name, OUT / "install" / name)
    shutil.copyfile(SITE / "installer.mjs", OUT / "install/installer.mjs")
    shutil.copyfile(SITE / "sets.mjs", OUT / "sets/sets.mjs")
    print(f"Site built in {OUT}")


if __name__ == "__main__":
    if sys.argv[1:] == ["web"]:
        standalone()
    else:
        main()
