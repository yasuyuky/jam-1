# JAM-1 firmware design proposal

JAM-1 is a proposed generative instrument for the M-VAVE FM-1. Let the band play and tap REC when you hear a phrase you want to keep. The last four complete bars become take A. Keep its bass line, let the drums and keys try something different, and capture take B. The first prototype should let you arrange those takes into a set, play it again on the FM-1 the next day, or take it into a DAW on a Mac.

## Playing and capturing a take

| Action | What the player hears and sees |
|---|---|
| Press PLAY | Drums, bass, and keys start on a shared beat and chord progression. The Jam screen shows the current bar and which take slots are in use. |
| Tap REC | Capture the **last four complete bars** in the first free slot, starting with A. Tap during bar 9, for example, and the display reads `A · BARS 5–8`. The band keeps playing. |
| Select A or B | The display shows the queued take and its start point. On the next downbeat, playback jumps to the start of that take and loops. |
| Select A, lock Bass, and return to Jam | On the next downbeat, A's bass line starts again from the top. Drums and keys improvise over its four bars of harmony. After a full pass, tap REC to capture that performance in B, including the locked bass. |
| Stop playback and open Set | Select takes in playback order. A → A → B → A plays once through and stops. Save on the FM-1 stores both the takes and their order. |

The prototype uses 4/4, one tempo and key per set, four bars per take, and two slots. On the Jam screen, two white keys select A and B. Three more lock the individual parts. Lit keys show the selection.

If the player taps REC before four bars have elapsed, the display shows how many bars remain. If both slots are full, the display says so. Replacing a take is a separate action that asks the player to choose a slot. An asterisk beside A or B marks a take held in RAM until the FM-1 finishes saving it.

## How the band plays together

The starting set runs at **104 BPM in D Dorian**, with two bars of Dm9 followed by two bars of G13. The bass repeats a two-bar riff and lands on the chord change. The drums listen for its accents and the keys listen for its rests.

| Part | What anchors the groove | Where the part can vary |
|---|---|---|
| Bass | A round, fingerstyle tone. Keep the opening note and the riff's main syncopations. | End the second pass with a rest, an octave jump, or a passing note into the next chord. |
| Drums | At the funk end, the kick follows the riff's accents and the snare holds beats two and four. At the electronic end, the kick moves toward four on the floor. | Open or close the hi-hat, add ghost notes, or play a fill at the end of bar four. The keys leave space on the beats occupied by the fill. |
| Keys | Play short clavinet or electric piano chords on offbeats the bass leaves open. Use a nearby inversion at the next chord change. | Answer a two-bar phrase with a short organ line. Toward the electronic end, give the same motif to a repeating synth with tempo-synced delay. |

The Jam screen has four knobs. **Pulse** moves the groove from funk toward four on the floor. **Energy** controls note density and how open the arrangement sounds. **Vary** sets how much the next phrase can change. **Echo** controls the delay send on the keys. Pulse and Vary affect the pattern at the next phrase boundary. Echo takes effect immediately.

A locked part keeps its events and sound from the original take. All three parts follow the same harmony and position in the phrase, so a fresh keyboard line can still land with the bass.

The arrangement evolves in four-bar phrases. The band usually holds a groove for two passes. On the third, the keys might answer the riff or drop out to feature the bass. The drums cue the return. Low Energy favors dropping parts out. High Energy favors opening the hats and driving the groove forward. Turning Vary all the way down holds the current arrangement. A sixteen-bar passage could introduce the riff, repeat it, bring in a keyboard response, then break and return.

## What a take records

Live generation and take playback drive the sound engine through the same performance events. Once the generator has applied swing, chosen fills, resolved chance events, and incorporated locked parts, it sends each event to the history buffer at the time it plays. A captured fill will still land on the same beat after the generator's rules change.

- **Timing and notes.** Use 96 ticks per quarter note, or 1,536 ticks for four bars. A drum hit carries its instrument, start tick, and velocity. Bass and keyboard notes carry pitch, start tick, duration, and velocity. Store each note of a chord separately. The stored ticks already include swing and are ready for playback.
- **Sounds and controls.** At each bar's downbeat, snapshot the sounds, mix, and Echo setting. Timestamp changes within the bar. Identify each sound by a versioned patch ID and its parameters. Keep the notes chosen by Pulse and Vary, plus the harmony, riff length, and generator settings needed to resume the jam. A separate audio recording can preserve the exact echo tail and oscillator phase heard during the performance.
- **Bar boundaries.** Keep the current bar and the four completed bars in RAM. If a pitched note was already sounding at the start of the take, retrigger it for its remaining duration. Release notes that extend past the end of the take at the boundary. When switching takes, release the outgoing notes and let effect tails decay naturally.
- **Capture budget.** Preallocate bar buffers. Tapping REC marks the four bars to keep. Protect those bars from reuse until the copy finishes, and keep copying, file encoding, and USB transfers outside the audio callback. The provisional budget is 512 events per take. At an estimated eight bytes per event, A and B together need about 8 KiB, plus history, patch data, and working memory. If a take exceeds capacity, report the overflow and keep the slot available. Measure the budget with the busiest pattern playing while the knobs are moving.

## Saving a set on a Mac

The proposed workflow uses a USB data cable and a transfer page in Chrome or Edge. Connect the FM-1, open the JAM-1 page, select **Connect**, allow MIDI access, then select **Save Set**. The browser downloads a file such as `evening-jam.jam1`, which the player can rename or copy in Finder. To restore it, open the file on the same page, check the set name, tempo, and take order, and select **Send to FM-1**. The page handles the data locally on the Mac.

DUB-1 already transfers sets from a browser or Python using USB MIDI SysEx. Its tools split the data into chunks and wait for acknowledgments. JAM-1 would reuse that approach, checking the device identity and protocol version before exchanging its own set format. DUB-1 uses `.dub1`. The JAM-1 transfer page and `.jam1` format are part of this proposal. [DUB-1 Sets](https://sbegueria.github.io/fm1-dub/sets/) · [DUB-1 transfer implementation](https://github.com/sbegueria/fm1-dub/blob/main/tools/dub1_set.py)

| File | Contents and use |
|---|---|
| Native set (`.jam1`) | Format ID and version, size, checksum, set name, tempo and key, performance events for A and B, sounds and control changes, harmony, generator settings, and take order. The Mac and FM-1 store the same data so the file can restore the set on the instrument. |
| Standard MIDI File (`.mid`) | On the Mac, expand the takes in playback order and export tempo, time signature, and separate drum, bass, and keyboard tracks. The player can assign instruments and edit each part in a DAW. |

Write to flash while playback is stopped. On import, stage the incoming set and check its length, version, checksum, event ranges, and take order before making it active. Keep the previous verified set available if the cable disconnects during transfer. On export, send a consistent snapshot of the captured set as it stood when the transfer began. DUB-1 documents a brief interruption to audio when it writes to flash. [DUB-1 manual](https://sbegueria.github.io/fm1-dub/manual/)

## Prototype milestones and acceptance criteria

1. **Listen to a set on the Mac.** Use the DUB-1 host simulator to render a funk-leaning and an electronic four-bar variation of the same riff. Listen for a bass line that stays recognizable as the kick changes, and for the keys leaving room for drum fills. [DUB-1 host simulator](https://github.com/sbegueria/fm1-dub/blob/main/EMULATOR.md)
2. **Capture the four bars just heard.** Tap REC during bar 9. Compare A's timing, pitches, velocities, and control changes with the performance log for bars 5–8. Lock A's bass and capture B. Verify that the bass matches while the keys vary. Also try capturing at startup, capturing with both slots full, and playing a note across a take boundary.
3. **Round-trip the files.** Save A → A → B → A, open it in a fresh session, and play the same sixteen bars with the same patches. Import the MIDI file into a DAW and verify all three parts' start points and lengths. After importing a damaged file, importing an unsupported version, or disconnecting during transfer, verify that the previously saved set still plays.
4. **Measure on the FM-1 and Mac.** With the patches loaded, measure free RAM, free flash, and audio processing time. Listen for dropouts during capture and USB reads. Save from the Mac browser, power-cycle the instrument, restore the file, and play the set. Use these measurements to decide whether more take slots will fit.

## Part editing and global controls

### Part pages on the FM-1 and Mac

Capture a take in A, lock its bass, return to Jam and give the keyboard player a different sound and response. Capture the result in B. The two bass performances should match while the keys keep their own sound and notes on every replay, including after a save and restore.

The FM-1 follows DUB-1's layer-button layout. A tap opens the matching editor and lights its button. Another tap on the active layer returns to Jam. EDIT + SEQ opens or closes the Set editor while stopped. HOME keeps its transport action of returning to live generation. EDIT + white key 5 also opens Chord, and white key 5 alone still locks Keys. The Mac control selector offers the same four part pages.

| Button | Page | Controls and behavior |
| --- | --- | --- |
| ENV | Chord | Sound (Auto, Clav, EP, Organ, Synth), Tone, Level and Echo shape the keyboard voice. Auto follows the existing arrangement rules. |
| ARP | Pings | Answer selects Off, Auto, More or Most for the keyboard player's single-note replies. Accent sets their velocity from 1 to 127. Chord strikes retain their velocities. |
| LFO | Bass | Level controls bass gain and Tone controls its second harmonic. |
| SEQ | Drums | Level controls kit gain. Hats selects Auto, Closed or Open for generated hi-hat strokes at their original ticks. |

Chord and Pings share the Keys event track, patch, mix and lock. Page changes preserve transport, take selection, and locks. All part controls latch on the next live bar except Echo, which retains its tick-timed automation. Captures store resolved sounds and levels in the existing bar snapshots. Ping velocities and hat choices are already in the note events. The v1 layout supports playback and transfer of these edits. Opening a set resets live part editor choices while its takes recall their captured performances.

### Subsequent increments

1. Give Bass a sound selector and controls for articulation, note length and approach notes. Give Drums kit selection, ghost notes and kick alignment with the bass. Add a phrase-only lock to audition another sound over the same notes.
2. Add a Global page with tempo, tap tempo and shared swing. Then add root, scale and a one- or two-chord progression. Queue harmonic changes at the next four-bar boundary. Define how locked pitches follow a new harmony before enabling transposition during a jam.
3. Extend the tempo-synced delay with division, feedback and per-part sends. Measure audio load and delay memory on the FM-1 at the slowest supported tempo.
4. Try one-shot fill, break and drop cues, selective mutation of the last bar of a take, and independent sound and playing-style presets. Capture should always preserve the result the player heard.

For Global, start with the set's existing 64–180 BPM range and root pitch class. Make tempo changes preserve the current tick and keep the delay in sync. Apply swing to new performances before capture so replay uses the stored timing. Offer Dorian, minor and major with progressions expressed in scale degrees. Keep A and B available at their recorded pitches when auditioning a different live harmony. A useful first test is to capture a swung bass riff, change the live groove, and compare its recorded ticks before and after saving the set.
