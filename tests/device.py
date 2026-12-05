"""Check set persistence across firmware reboots using emulated USB MIDI."""

import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile

CHUNK = 96
PREFIX = bytes.fromhex("f0 7d 4a 31 01")


def frame(command, offset=0, data=b""):
    packed = bytes(n for b in data for n in (b >> 4, b & 15))
    return PREFIX + bytes((command, 1, offset % 128, offset // 128)) + packed + b"\xf7"


def boot(emulator, firmware, directory, messages):
    schedule = ";".join(f"{1600 + 100*i}:{msg.hex()}" for i, msg in enumerate(messages))
    run = subprocess.run(
        [emulator, "--fwsc", firmware, "--flash", "flash.bin", "--usb", "--lcd-only",
         "--shot", str(2200 + 100 * len(messages))],
        cwd=directory, check=True, capture_output=True, text=True,
        env={**os.environ, "FM1_NO_PLAY": "1", "FM1_USB_SEND": schedule},
    )
    log = run.stdout + run.stderr
    replies = [bytes.fromhex(s) for s in re.findall(r"usb in: +([0-9a-f ]+)", log)]
    assert len(replies) == len(messages), log
    for msg, reply in zip(messages, replies):
        assert reply[:5] == PREFIX and reply[5] == (msg[5] | 64), reply.hex()
        assert reply[6:9] == msg[6:9] and reply[9] == 0 and reply[-1] == 247, reply.hex()
    return [r[10:-1] for r in replies]


def check(emulator, firmware, file):
    data = file.read_bytes()
    offsets = range(0, len(data), CHUNK)
    write = [frame(5, i, data[i:i+CHUNK]) for i in offsets]
    with tempfile.TemporaryDirectory() as directory:
        Path(directory, "work").mkdir()
        boot(emulator, firmware, directory, [frame(1), frame(4, len(data)), *write,
                                            frame(6, len(data))])
        # Simulate an unplug partway through the next import.
        boot(emulator, firmware, directory, [frame(4, len(data)), write[0]])
        size, *chunks = boot(emulator, firmware, directory,
                             [frame(2), *(frame(3, i) for i in offsets)])
    assert size == bytes((len(data) % 128, len(data) // 128))
    restored = bytes((a << 4) | b for chunk in chunks for a, b in zip(chunk[::2], chunk[1::2]))
    assert restored == data
    print(f"PASS: {len(data)} bytes survived a reboot and an interrupted USB import")


if __name__ == "__main__":
    if len(sys.argv) != 4:
        raise SystemExit("usage: python3 tests/device.py PATH/TO/fm1-live FIRMWARE.fwsc SET.jam1")
    check(*(Path(arg).resolve() for arg in sys.argv[1:]))
