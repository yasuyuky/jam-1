"""Check the published artifact at the same project subpath GitHub Pages uses."""
import hashlib
import sys
from html.parser import HTMLParser
from pathlib import Path
from urllib.parse import urljoin, urlsplit
from zipfile import ZipFile


class Page(HTMLParser):
    def __init__(self, path):
        super().__init__()
        self.links = []
        self.ids = {}
        self.feed(path.read_text())

    def handle_starttag(self, tag, attrs):
        attrs = dict(attrs)
        if "id" in attrs:
            self.ids[attrs["id"]] = attrs
        self.links.extend(attrs[key] for key in ("href", "src") if key in attrs)
        if "srcset" in attrs:
            self.links.extend(candidate.split()[0] for candidate in attrs["srcset"].split(","))


def check(site):
    base = "https://example.org/jam-1/"
    pages = {path: Page(path) for path in site.rglob("*.html")}
    for path, page in pages.items():
        url = urljoin(base, path.relative_to(site).as_posix())
        for link in page.links:
            target = urlsplit(urljoin(url, link))
            if target.hostname != "example.org":
                continue
            assert target.path.startswith("/jam-1/"), (path, link)
            dest = site / target.path.removeprefix("/jam-1/")
            if dest.is_dir():
                dest /= "index.html"
            assert dest.is_file(), (path, link)
            if target.fragment:
                assert target.fragment in pages[dest].ids, (path, link)

    home = pages[site / "index.html"]
    assert {"emu/", "install/", "sets/", "manual/", "cheatsheet/"} <= set(home.links)
    assert "disabled" in pages[site / "emu/index.html"].ids["instrument"], "Controls must wait for the emulator"
    transfers = pages[site / "sets/index.html"].ids
    assert all("disabled" in transfers[key] for key in ("connect", "file", "backup", "send"))
    downloads = site / "downloads"
    firmware = (downloads / "jam-1.fwsc").read_bytes()
    install = pages[site / "install/index.html"].ids["install"]
    assert hashlib.sha256(firmware).hexdigest() == install["data-sha256"]
    markers = firmware[47:960:48]
    product = "".join(chr((m - i - 1) % 256) for i, m in enumerate(markers) if m != 0x7d)
    assert product == install["data-product"] == "FM-1_740001"
    assert b"FELUCCA-LOADER-1" in firmware
    assert (site / "emu/jam.wasm").read_bytes().startswith(b"\0asm")
    assert (downloads / "evening-jam.jam1").read_bytes().startswith(b"JAM1")
    assert (downloads / "evening-jam.mid").read_bytes().startswith(b"MThd")
    with ZipFile(downloads / "jam-1-source.zip") as archive:
        assert {"jam-1/src/jam.c", "jam-1/fm1/panel.inc", "jam-1/fm1/storage.inc",
                "jam-1/web/panel.c", "fm1-dub/firmware/src/gfx.c", "jam-1/LICENSE", "fm1-dub/tools/fm1_install.py",
                "fm1-dub/LICENSING.md"} <= set(archive.namelist())
    print(f"PASS: {len(pages)} Pages routes, local links and release downloads")


if __name__ == "__main__":
    check(Path(sys.argv[1]))
