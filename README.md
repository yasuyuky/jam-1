# JAM-1

JAM-1 is experimental custom firmware for the M-VAVE FM-1. A drum kit, fingerstyle bass and keys improvise over a four-bar Dorian vamp. When you hear a phrase worth keeping, press **REC** to capture the last four complete bars. Lock one player's part, let the other two respond, and keep that version in a second slot.

## Play on a Mac

The browser runs the same sequencer and synthesis code as the firmware. Install the Xcode Command Line Tools and the `wasm-ld` linker (`brew install lld`), then start the local instrument.

```sh
make serve
```

Open [the local instrument](http://127.0.0.1:8765) in Chrome or Edge.

1. Click **Play**. Turn **Pulse** up for a four-on-the-floor kick, **Energy** for busier hats and comping, **Vary** for phrase changes, and **Echo** for delay on the keys.
2. Click **Capture** during bar 9 to keep bars 5–8 in A. Click **Take A**. When the loop starts, select **Bass** under the part locks and click **Return to jam**.
3. Let the band finish four bars with the locked bass and click **Capture** again. Stop playback, then click **Append A**, **Append A**, **Append B**, **Append A**. **Play order** plays the sixteen-bar set once.
4. Name the set and choose **Save set** to download a `.jam1` file. **Open set** restores its notes, sounds, controls and take order in a fresh session. **Export MIDI** produces separate drums, bass and keys tracks with tempo and time signature for your DAW.

To copy a set from a JAM-1 device, use a USB data cable, select **Connect USB**, and allow MIDI SysEx access. Select **Read set**, then **Save set**. To restore a file, stop playback on the instrument, choose **Open set** in the browser and select **Send set**. A complete, validated transfer replaces the set saved on the device. The page processes the music locally.

The Mac workflow has been tested in Chrome on both an emulated and a physical FM-1. On the physical unit, Chrome downloaded a byte-for-byte copy of the uploaded set, including after a power cycle. The unit played the saved sixteen-bar order and stopped. macOS may show the previous firmware's MIDI port name after an update. The browser checks the JAM-1 protocol when connecting. LMMS imported the MIDI export, and all 448 notes in the example matched the native set in pitch, velocity and timing.

### Edit a part while the band plays

Tap a layer button on the FM-1 or choose its page under **Controls** in the browser. On the FM-1 the selected button lights up. Tap it again to return to the Jam knobs. Switching pages keeps the band playing and preserves take selection and locks.

| FM-1 | Page | Encoders from left to right |
| --- | --- | --- |
| ENV | Chord | Sound (Auto, Clav, EP, Organ, Synth), Tone, Level, Echo |
| ARP | Pings | Answer (Off, Auto, More, Most), Accent (reply velocity) |
| LFO | Bass | Level, Tone (upper harmonic strength) |
| SEQ | Drums | Level, Hats (Auto, Closed, Open) |

Chord shapes the keyboard voice. Pings shapes its single-note replies. Both use the Keys sound, level, delay send and take lock. Turn Answer off to leave only chord comping. More adds replies in the second bar of each riff and Most can answer in both bars. Hats changes the sound of existing hi-hat hits.

Part edits apply on the next live bar for an unlocked part. Echo is shared with the Jam page and responds as you turn it. To hear a comparison, capture A, select it, lock Bass and return to Jam. Choose Organ on Chord and Most on Pings. Let four complete edited bars play and capture B. Each take keeps its own sounds, levels, notes and echo changes when saved and reopened. The live part selectors return to their defaults on import.

## FM-1 controls

| Control | Jam | Set |
| --- | --- | --- |
| PLAY | Start or stop the band | Play the order once or stop |
| REC | Capture A, then B | Remove the last entry while stopped |
| White keys 1–2 | Queue A or B for the next downbeat | Append A or B while stopped |
| EDIT + white key 1 or 2 | Replace that take with the last four bars | |
| EDIT + white key 5 | Switch Jam / Chord controls | |
| White keys 3–5 | Lock drums, bass or keys from the selected take | |
| HOME | Return to live generation on the next downbeat | Return to Jam |
| ENV / ARP / LFO / SEQ | Select Chord / Pings / Bass / Drums | Select that part |
| EDIT + SEQ | Open Set while stopped | Return to Jam while stopped |
| SAVE | Store takes and order while stopped | Same |
| GLO | Show peak audio processing load and underrun count | Same |

On the Jam page the four encoders control Pulse, Energy, Vary and Echo. Turn Vary to zero to repeat the phrase you just heard. The lit take key shows the selected source and a queued take blinks until the downbeat. An asterisk beside a slot means its latest capture is in RAM. Each take holds up to 512 events at 96 ticks per quarter note. An order holds up to 32 entries.

## Build and test

Use a C compiler, Git, Make, Python 3, Node.js with `node:test`, and a Clang installation with WebAssembly support. The first host build fetches the pinned DUB-1 platform and generates the panel font with Pillow.

```sh
python3 -m venv .build/venv
source .build/venv/bin/activate
python -m pip install Pillow
make test demo
```

`make test` exercises retrospective capture, part locking, set playback, simulated flash interruptions, the Mac transfer client and MIDI export. `make demo` writes two four-bar WAV examples and the sixteen-bar `evening-jam` set in WAV, native and MIDI formats to `build/demo/`. To convert another set, pass its filename and the MIDI output filename to the converter.

```sh
node tools/export-midi.mjs build/demo/evening-jam.jam1 build/demo/copy.mid
```

### FM-1 package

After the host build, install JieLi's Linux toolchain and obtain its AC79 SDK. On macOS, start Docker with Linux x86-64 support and place the repository in a directory shared with Docker.

```sh
sh .build/fm1-dub/tools/get_toolchain.sh .build/jieli
git clone --depth 1 --branch AC79NN_SDK_V1.2.1_2023-12-13 \
  https://gitee.com/Jieli-Tech/fw-AC79_AIoT_SDK.git .build/sdk
make firmware
```

The build checks the three SDK files against the platform's SHA-256 digests and writes `build/jam-1.fwsc`. Set `AC79_SDK` or `JIELI_TOOLCHAIN` to reuse an existing installation. The device test accepts the path to **fm1-live** v0.5.1, the package and a sample set.

```sh
python3 tests/device.py /path/to/fm1-live build/jam-1.fwsc build/demo/evening-jam.jam1
```

The test boots the package, writes a set over emulated USB MIDI, interrupts a second import and compares the file read after reboot with the original. In a separate strict-mode run, the emulated FM-1 captured take A and served a USB read during playback. Its panel showed a peak of 18% for the latest measurement window and zero underruns at bar 6. Audio headroom during capture and USB reads still needs measurement on the physical unit. See the [design and acceptance criteria](DESIGN.md) and the [FM-1 emulator](https://github.com/joakimeriksson/fm1-emu).

### Capacity on the FM-1

The linker reports the following allocations with the three instruments, delay line and capture history included.

| Region | Used | Capacity | Remaining |
| --- | ---: | ---: | ---: |
| Application flash slot | 83,312 B | 581,564 B | 498,252 B |
| Static data and BSS | 21,852 B | 98,304 B | 76,452 B |
| Sample and capture pool | 223,976 B | 278,528 B | 54,552 B |

Two full takes occupy 8,392 bytes of the 16,128-byte flash frame used for one set. A third full take would exceed the 9,000-byte transfer buffer. The prototype keeps two slots pending measurements on a physical unit.

## Credits

JAM-1 uses the FM-1 hardware and host ports from DUB-1 v1.6.0, built on AMB-1 and the Felucca platform by Leo Kuroshita and Hügelton Instruments. JAM-1 and the platform code use GPL-3.0-only. The Barlow Semi Condensed panel font uses the SIL Open Font License 1.1. The build obtains the font and platform tools from the pinned upstream revision. [License](LICENSE) · [Upstream credits and third-party notices](https://github.com/sbegueria/fm1-dub/blob/97c320e7c91005d4881f0f76b92bdf722c47228f/LICENSING.md).
