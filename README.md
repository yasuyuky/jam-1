# JAM-1

JAM-1 is experimental custom firmware for the M-VAVE FM-1. Drums, bass, chord stabs, an optional melodic Lead and answering pings improvise over a four-bar progression. The opening vamp is in D Dorian. When you hear a phrase worth keeping, press **REC** to capture the last four complete bars. Lock one player's part, let the other parts respond, and keep that version in a second slot.

## Project site

[Open the JAM-1 site](https://yasuyuky.github.io/jam-1/) to play the browser emulator, install the firmware, back up a set, or print the panel cheat sheet. The site includes a player manual and an example set to try. The emulator runs locally in the browser. Installing firmware and transferring sets require desktop Chrome or Edge and a USB data cable.

To preview the entire site with the build dependencies and FM-1 toolchain below, run `make serve-site` and open [the local site](http://127.0.0.1:8766/). The site build packages the firmware and its corresponding source together in `build/site/downloads/`.

The GitHub Pages workflow builds and tests pull requests, then publishes `build/site/` on pushes to `main`. It can also be run from the Actions tab.

## Play on a Mac

The browser runs the FM-1 panel, 240 × 240 LCD renderer, sequencer and synthesizer from the JAM-1 firmware. Install the Xcode Command Line Tools and the `wasm-ld` linker (`brew install lld`), then build the local instrument. The first build fetches the pinned FM-1 platform and uses Pillow to generate its screen font.

```sh
python3 -m venv .build/venv
.build/venv/bin/pip install Pillow
make serve PYTHON=.build/venv/bin/python
```

Open [the local instrument](http://127.0.0.1:8765) in Chrome or Edge. Press PLAY on the panel, drag knobs vertically and hold Shift to use EDIT with another control. The panel’s SAVE button keeps a stopped set in this browser across reloads. **Performance editor** exposes the same musical state as labelled controls. **Set files and MIDI** holds the arrangement, file and USB controls used below. The GLO display reports the browser's panel refresh rate. CPU peak and audio underruns are measured on the physical FM-1.

1. Click **Play**. Turn **Pulse** up for a four-on-the-floor kick, **Energy** for busier hats and comping, **Vary** for phrase changes, and **Echo** for delay on the keys.
2. Click **Capture** during bar 9 to keep bars 5–8 in A. Click **Take A**. When the loop starts, select **Bass** under the part locks and click **Return to jam**.
3. Let the band finish four bars with the locked bass and click **Capture** again. Stop playback, then click **Append A**, **Append A**, **Append B**, **Append A**. **Play order** plays the sixteen-bar set once.
4. Name the set and choose **Save set** to download a `.jam1` file. **Open set** restores its notes, sounds, controls and take order in a fresh session. **Export MIDI** produces separate drums, bass and keys tracks with tempo and time signature for your DAW.

To copy a set from a JAM-1 device, use a USB data cable, select **Connect USB**, and allow MIDI SysEx access. Select **Read set**, then **Save set**. To restore a file, stop playback on the instrument, choose **Open set** in the browser and select **Send set**. A complete, validated transfer replaces the set saved on the device. The page processes the music locally.

The Mac workflow has been tested in Chrome on both an emulated and a physical FM-1. On the physical unit, Chrome downloaded a byte-for-byte copy of the uploaded set, including after a power cycle. The unit played the saved sixteen-bar order and stopped. macOS may show the previous firmware's MIDI port name after an update. The browser checks the JAM-1 protocol when connecting. LMMS imported the MIDI export, and all 448 notes in the example matched the native set in pitch, velocity and timing.

### Build a progression and drum pattern

1. Open **Global Scale**. Set the root with K2 or a piano key and the scale with K3. K3 offers all seven diatonic modes, major and minor pentatonic, Ryukyu, and finally Custom. With C as the root, Ryukyu uses C, E, F, G and B. In a preset, EDIT + white key 1, 2 or 3 selects Major, Natural minor or Dorian. In **Custom**, hold EDIT and tap a key to add or remove that note. The tonic stays on. An ordinary key press changes the root and transposes the whole scale. In the browser, use **Root** to transpose and click the note buttons to edit. Custom starts from Dorian and remembers your selection when you switch presets. K1 changes tempo and K4 adds swing. Press SEL (**Generate phrase** in the browser) to generate a new melodic variation.
2. Open **Global Progression**. K1 selects one of four bars. Set slot 2 to E♭maj7 by tapping E♭ and choosing Major and maj7 with K3 and K4. Press SEL to generate the surrounding chords. Successive presses alternate free walks with twelve four-bar patterns, including I–V–vi–IV, ii–V–I–I and a descending bass line. Set all four slots to Generated to hear each complete pattern. Written slots keep their literal chords. Hold inherits the preceding chord, including across the loop boundary. Use K2 to return a slot to Generated.
3. Press **SEQ** for the kit. From any drum page, tap one of the five leftmost black keys to select Kick, Snare, Open Hat, Closed Hat or Clap, in that order. The selected black key lights up. The sixteen white keys (F3–G5) span one bar. Tap a step to flip and pin it, or hold EDIT and tap to release it. Press SEL to regenerate the lane around its pinned hits and rests. On Kit, SEL regenerates all five lanes. In the browser, choose a lane and click its cells. Enable **Release pins** to return individual cells to the generator.
4. Press **PLAY** to listen. During live playback, drum and sound edits apply at the next bar. Root, scale, progression and melodic variations apply together at the next four-bar boundary. While auditioning a take, edits prepare the next live performance. REC captures what actually played.

## FM-1 controls

| Button | Repeated presses | ALGORITHM |
| --- | --- | --- |
| HOME | Global Groove → Scale → Progression → Mixer | Pings level on Mixer |
| ENV | Chord → Voicing → Tone | Chord instrument |
| ARP | Lead Phrase → Lead Mix → Pings → Ping Rhythm → Ping Tone → Lead Timing | Lead or Pings sound |
| LFO | Bass → Riff → Tone | Bass instrument |
| SEQ | Kit → Kick → Snare → Open Hat → Closed Hat → Clap | Whole kit or the selected voice |

Turn **SELECT** clockwise to move forward one page per click in the current group, or counterclockwise to go back. The pages wrap in both directions. For example, on Snare, turn left once to edit Kick. You can change pages during playback.

Entering a part opens its first page. Read the four knob faces left to right for K1–K4. Turn slowly for single steps on levels, tempo and other wide ranges. Fast turns in one direction advance two or four steps per detent. Reversing direction starts with a single step. In the browser, focus a slider and turn the mouse wheel for the same fine or accelerated adjustment. On a drum lane they control density, accent, variation and level. Turn ALGORITHM to audition sounds. Chord, Pings and Lead offer Clav, EP, Organ, Synth, Bell, Reed and Mallet. Bass offers Finger, Pick, Sub and Rubber. Selecting a whole kit (Studio, Deep, Tight, Dust or Metal) loads all five voices. Chord and Pings have independent sounds and envelopes and share the Keys take lock.

| Control | Live editors | Set |
| --- | --- | --- |
| PLAY | Start or stop the selected source | Start the order or stop |
| REC | Capture the last four complete bars into A, then B | Remove the last entry while stopped |
| SEL on Groove | Generate a new Lead riff and turn Lead on | |
| EDIT + SEL on Groove | Generate a new band variation for the unlocked parts | |
| Groove white keys 1 / 2 / 6 | Select A / B / Live. Start with PLAY when stopped, or switch at the next downbeat while running. | White keys 1–2 append A or B while stopped |
| Groove white keys 3–5 / 7 | Toggle Drums, Bass, Keys / Lead locks from the selected take | |
| EDIT + Groove white key 1 or 2 | Replace take A or B | |
| EDIT + SEQ | Open Set while stopped | Return to Groove while stopped |
| SAVE | Save takes, order and editor settings while stopped | Same |
| GLO | Show peak audio load, underruns and panel frames per second | Same |

On **Global Mixer**, K1–K4 balance Drums, Bass, Chord and Lead. Turn ALGORITHM for Pings. In the browser, choose **Global Mixer** under **Controls** to see all five sliders. Each level runs from 0 (muted) to 127 (full). The mix applies immediately to Live, locked parts, takes and the set order. Existing echoes ring out. Saving the set keeps the mix, so you can rebalance the original takes later. MIDI export combines the mixer and captured levels in each channel’s volume messages.

HOME changes the editor and preserves the transport and its selected source. The Groove knobs control Pulse, Energy, Vary and Echo. A capture marked with an asterisk is in RAM. Each take holds up to 512 events at 96 ticks per quarter note. The order holds up to 32 entries.

To compare candidates, open **Global Groove** and press **SEL** for Lead or **EDIT + SEL** for the band. The browser labels these buttons **New lead riff** and **New band variation**. During live playback, each gesture cues the first bar of the progression on the next downbeat. Press several times before that beat to hear the latest candidate. The Lead gesture keeps the backing recipe. The band gesture regenerates free drum steps, bass and keyboard figures, generated chords and the unlocked Lead. Written chords, Hold slots, drum pins, locks, key, tempo and sounds carry over. While stopped, press PLAY in Live to listen. During take playback, the new recipe waits for Live.

On any Lead page, white key 1 switches the melody on or off. Try C Ryukyu with the initial progression and Vary at 64. The first riff climbs E–F–G. In the second half of each pass the same accented E and F return. On the fourth pass listen for G–B–high C over the G bass. In D Dorian the corresponding climb is B–C–D. Set Pings Answer to More to hear replies in the rests. Phrase adjusts Range, Leap, Length and Rest. Mix adjusts Level, Brightness, Register and Echo.

On **Lead Timing**, turn K1 (**Repeat** in the browser) to choose **1/2x** (2 bars), **1x** (4 bars) or **2x** (8 bars). The change starts at the next four-bar boundary. Each capture still holds the last four complete bars, and a locked Lead repeats its recorded timing.

### Change the feel of a performance

- Turn Lead on with **ARP** and white key 1. On **Pings**, set **Answer** to **Most** and **Reply** on Ping Tone to **Copy**. Listen for the chords thinning to two notes behind the tune and its replies, then opening up in the gaps. In the opening Dm9–G13 vamp, the lower F stays put while C moves down to B. The **Voices** setting on Voicing still limits the number of notes.
- Press **LFO** twice from Groove to open **Bass Riff**. Set K4 (**Approach**) to **On**. With the starting groove and Vary at zero, listen for F leading into G at bar three and E leading back to D at the loop. **Auto** lets the band choose the ending and **Off** skips the approach. Lock Keys to have the live bass follow the chords in a take, even if you captured it partway through the progression.
- On **Global Groove**, turn ALGORITHM or choose **Band feel** in the browser. Try **Half-time**, **Funk** and **Four-floor** with the Lead from A locked. The bass, drum and chord patterns switch on the next live bar. **Classic** plays the original groove.
- During Live, tap Groove white key **8** for a one-bar **Break**, or **9** for a **Fill**. The latest cue starts at the next downbeat. A break features Lead and locked parts. A fill adds a snare roll and clap on the last beat. REC captures the result.
- On **Lead Timing**, press **EDIT + REC**, play two to four notes within two bars, release the last note, then press **EDIT + REC** again. In the browser use **Learn motif**, the note buttons and **Use motif**. Try a short D, a rest, then F. **New ending** keeps your opening. **New phrase** returns to generated openings.
- On **Ping Tone**, set **Reply** to **Copy** or **Reverse** and set **Answer** on the Pings page to **Most** to hear the exchange frequently. Pings borrows the last two Lead notes and their spacing when the rest is long enough. Reverse plays their pitches in the opposite order.
- On **Global Progression**, move K1 past bar four to **4.3**. Tap a root and set quality and extension to add a chord on beat three. Turn K2 to **Off** to hold the main chord through the bar. The browser provides the same **4.3** slot. Try Em in bar four followed by A7 at 4.3, returning to Dm.

Press SEL for a new melody or EDIT + SEL for a new ending. The browser offers **New phrase** and **New ending**. The underline marks the edited bars and the vertical cursor follows playback. Phrase edits take effect at the next four-bar boundary. Mix and enable changes take effect at the next live bar. Set Vary to zero to repeat a phrase. The Lead lock plays its take, including its rests. The Lead on/off switch controls the live generator when the lock is released.

New Lead phrases use version 7. At Vary 64 or higher, listen across sixteen bars. The first pass gives a short answer. The second holds its last note. The third lands an eighth note ahead of bar four and sustains across the downbeat. The fourth climbs to the upper tonic, then the cycle starts again. Lower Vary slows the development. At 32 each stage lasts two passes. At zero the current stage repeats. **SEL** selects a new opening from five figures. **EDIT + SEL** chooses a new ending for the same opening and restarts the cycle. **Leap** controls pitch intervals, **Length** controls sustain, and lowering **Rest** brings an echo into bar two. Saved versions 4–6 use their original generator until **New phrase** or an unlocked Global Scale phrase regeneration. Versions 1–3 open with Lead off. MIDI exports from version 4 onward include a Lead track on channel 4.

Sets using the additional scales or custom notes are saved as version 3. The editor continues to open v1 and v2 files. Version 2 sets save the generation seeds, progression, controls, drum pins and resolved sounds for captured bars. Version 1 sets open with their original timing and shared keyboard sound. MIDI export uses the captured notes and sends independent chord and ping programs on separate channels of the Keys track.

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

The test boots the package, writes a set over emulated USB MIDI, interrupts a second import and compares the file read after reboot with the original. On a physical FM-1, the update preserved both takes and their four-entry order. After the instrument restarted, all 2,032 bytes of its version 1 set matched the pre-update USB backup.

| GLO readout | Peak audio load | Underruns | Panel refresh |
| --- | ---: | ---: | ---: |
| Physical FM-1 during playback with the v2 firmware, read from the panel | 26% | 0 | 10 fps |
| Strict emulator with the v4 firmware, sustained Lead and four drum hits per sixteenth during USB readback | 53% | 0 | 9 fps |
| Strict emulator with the v2 firmware at bar 6 in a run with playback, capture and a USB read | 23% | 0 | 9 fps |

See the [design and acceptance criteria](DESIGN.md) and the [FM-1 emulator](https://github.com/joakimeriksson/fm1-emu).

### Capacity on the FM-1

The firmware build reports application size, static RAM and pool usage against their linker limits. The two take slots share a 9,000-byte transfer buffer. A compile-time check verifies that two full 512-event takes and the version 4 editor settings fit. The emulator transferred two full takes (8,742 bytes) and returned a byte-identical set after reboot.

## Credits

JAM-1 uses the FM-1 hardware and host ports from DUB-1 v1.6.0, built on AMB-1 and the Felucca platform by Leo Kuroshita and Hügelton Instruments. JAM-1 and the platform code use GPL-3.0-only. The Barlow Semi Condensed panel font uses the SIL Open Font License 1.1. The build obtains the font and platform tools from the pinned upstream revision. [License](LICENSE) · [Upstream credits and third-party notices](https://github.com/sbegueria/fm1-dub/blob/97c320e7c91005d4881f0f76b92bdf722c47228f/LICENSING.md).
