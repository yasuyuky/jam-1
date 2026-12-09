"""Build JAM-1 against the device and host ports from a pinned DUB-1 release."""
from pathlib import Path
import os
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
UP = ROOT / ".build/fm1-dub"
WORK = ROOT / ".build/platform"
PIN = "97c320e7c91005d4881f0f76b92bdf722c47228f"
PRODUCT = "FM-1_740001"


def run(*args, **kwargs):
    subprocess.run(args, check=True, **kwargs)


def prepare():
    if not UP.exists():
        UP.parent.mkdir(exist_ok=True)
        run("git", "clone", "--depth", "1", "--branch", "v1.6.0",
            "https://github.com/sbegueria/fm1-dub.git", UP)
    if subprocess.check_output(["git", "-C", UP, "rev-parse", "HEAD"], text=True).strip() != PIN:
        raise SystemExit("Unexpected DUB-1 revision in " + str(UP))
    for name in ("firmware", "tools", "assets"):
        shutil.copytree(UP / name, WORK / name, dirs_exist_ok=True)
    app = WORK / "firmware/src"
    dst = app / "jam"
    shutil.copytree(ROOT / "src", dst, dirs_exist_ok=True)
    for name in ("panel.inc", "storage.inc"):
        shutil.copyfile(ROOT / "fm1" / name, dst / name)
    run("patch", "-s", "-p1", "-i", str(ROOT / "fm1/platform.patch"), cwd=WORK)
    host = (UP / "host/amb_host.c").read_text()
    host = host[host.index("#define EN_HOST 1"):host.index("/* -------------------------------------------------------------- app ---")]
    host = host.replace("extern volatile uint8_t en_playing, en_frozen, en_ext;",
                        '#include "jam/jam.h"\n#define en_playing jam_playing')
    (WORK / "host").mkdir(exist_ok=True)
    (WORK / "host/port.inc").write_text(host)
    return app


def fonts():
    gen = WORK / "build/gen"
    gen.mkdir(parents=True, exist_ok=True)
    if not (gen / "felucca_font.h").exists():
        run(sys.executable, "tools/gen_font_noraqm.py", "tools/gen_font.py",
            "build/gen/felucca_font.h", cwd=WORK)


def firmware():
    import importlib.util
    path = WORK / "tools/build.py"
    spec = importlib.util.spec_from_file_location("dub_build", path)
    build = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(build)
    build.O2_UNITS = ["jam/" + f for f in ("parts.c","lead.c","harmony.c","jam.c","audio.c","file.c","wire.c")]
    build.CFLAGS += ["-DJAM_DEVICE", "-Ifirmware/src/jam"]
    build.PRODUCT = PRODUCT
    build.generate = fonts
    sdk = Path(os.environ.get("AC79_SDK", ROOT / ".build/sdk")).resolve()
    import hashlib
    for rel, digest in build.SDK_SHA256.items():
        blob = sdk / "cpu/wl82/tools" / rel
        if not blob.is_file() or hashlib.sha256(blob.read_bytes()).hexdigest() != digest:
            raise SystemExit("Missing or unverified SDK file: " + str(blob))
    os.environ.setdefault("JIELI_TOOLCHAIN", str(ROOT / ".build/jieli/toolchain"))
    sys.argv = [str(path), "--sdk", str(sdk)]
    os.chdir(WORK)
    build.main()
    out = ROOT / "build/jam-1.fwsc"
    out.parent.mkdir(exist_ok=True)
    shutil.copyfile(WORK / "build/amb.fwsc", out)
    print(out)


if __name__ == "__main__":
    prepare()
    if sys.argv[1:] == ["firmware"]:
        firmware()
    elif sys.argv[1:] == ["host"]:
        fonts()
    else:
        raise SystemExit("usage: build_fm1.py host|firmware")
