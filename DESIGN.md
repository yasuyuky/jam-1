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

On an approach ending, use the last bass attack on beat four of the second riff bar. Choose a scale note adjacent to the next bar's root, preferring motion from the current root toward the next when both neighbors are equally close. Use the active progression through the loop boundary, including Hold and written chords. With Keys locked, both the current harmony and the destination come from the captured bars. Keep rests intact.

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

### Original part pages (v1)

Capture a take in A, lock its bass, return to Jam and give the keyboard player a different sound and response. Capture the result in B. The two bass performances should match while the keys keep their own sound and notes on every replay, including after a save and restore.

The v1 firmware used the following controls. See [Performance controls](#performance-controls) for the current layout. A tap opens the matching editor and lights its button. Another tap on the active layer returns to Jam. EDIT + SEQ opens or closes the Set editor while stopped. HOME keeps its transport action of returning to live generation. EDIT + white key 5 also opens Chord, and white key 5 alone still locks Keys. The Mac control selector offers the same four part pages.

| Button | Page | Controls and behavior |
| --- | --- | --- |
| ENV | Chord | Sound (Auto, Clav, EP, Organ, Synth), Tone, Level and Echo shape the keyboard voice. Auto follows the existing arrangement rules. |
| ARP | Pings | Answer selects Off, Auto, More or Most for the keyboard player's single-note replies. Accent sets their velocity from 1 to 127. Chord strikes retain their velocities. |
| LFO | Bass | Level controls bass gain and Tone controls its second harmonic. |
| SEQ | Drums | Level controls kit gain. Hats selects Auto, Closed or Open for generated hi-hat strokes at their original ticks. |

Chord and Pings share the Keys event track, patch, mix and lock. Page changes preserve transport, take selection, and locks. All part controls latch on the next live bar except Echo, which retains its tick-timed automation. Captures store resolved sounds and levels in the existing bar snapshots. Ping velocities and hat choices are already in the note events. The v1 layout supports playback and transfer of these edits. Opening a set resets live part editor choices while its takes recall their captured performances.

## Performance controls

Start with D Dorian, generate a progression, keep the second chord, then build a drum groove around it. Pin a kick on beat one and silence an unwanted pickup. Generate another variation while those two decisions stay in place. REC still captures the last four complete bars as heard. The [playing guide](README.md#fm-1-controls) lists the panel gestures for these pages.

### Navigation and transport

The first press of a part button opens its overview. Further presses advance one page per press and wrap to the overview. Entering from another part starts at its overview. The illuminated button identifies the part, and the display names the page and its position, such as `DRUMS · SNARE 3/6`. ALGORITHM always selects a sound within the current part.

| Button | Page cycle | ALGORITHM target |
| --- | --- | --- |
| ENV | Chord → Voicing → Tone | Chord instrument on every page |
| ARP | Pings → Rhythm → Tone | Single-note reply instrument on every page |
| LFO | Bass → Riff → Tone | Bass instrument on every page |
| SEQ | Kit → Kick → Snare → Open Hat → Closed Hat → Clap | Whole kit on Kit. Only the selected drum voice on a lane page. |
| HOME | Global Groove → Global Scale → Global Progression | Sound selection belongs to the four part buttons. |

The [proposed Lead part](#proposed-lead-part) extends ARP with two Lead pages. The table above describes the current firmware.

Use these initial encoder labels on the part pages. A dash leaves the encoder idle and its knob face dim.

| Part | Overview (K1–K4) | Second page (K1–K4) | Third page (K1–K4) |
| --- | --- | --- | --- |
| Chord | Level, Density, Gate, Echo | Inversion, Spread, Register, Voices | Brightness, Attack, Release, — |
| Pings | Answer, Accent, Level, Echo | Subdivision, Gate, Octave, Variation | Brightness, Attack, Release, — |
| Bass | Level, Tone, Gate, Density | Riff length, Syncopation, Octave, Approach | Brightness, Attack, Release, — |
| Drums | Kit level, Density, Accent, Variation | Kick and subsequent lane pages use the four lane controls below | Same lane controls |

Kit density, accent and variation act across the kit. Lane controls refine the selected voice. Unassigned keys, SEL and ALGORITHM have no action on pages without a binding. Consume EDIT + SEQ before plain SEQ: while running, show “Stop to open Set” and keep the page. EDIT alone arms a modifier without changing a page.

Give Chord and Pings independent patch IDs and voice routing so changing the ping sound leaves the chord attacks intact. The existing Keys lock can still lock both performances together. For drums, choosing a whole kit loads its five voice defaults. Turning ALGORITHM on Snare then replaces just that snare. Display the resulting kit as customized. Apply sound changes to new attacks from the next bar and let sounding notes finish.

HOME only opens or cycles Global pages. It preserves the running clock, stopped state, live/take/set source, queued transition and locks. PLAY starts or stops the selected source. On Global Groove, white keys 1–2 select A/B, white keys 3–5 operate the existing locks, and white key 6 selects Live. A source selected while stopped is armed for PLAY. A source selected while running changes on the next downbeat. The browser's Return to jam action follows the same rule. EDIT + SEQ remains the stopped-only Set shortcut, and PLAY on Set starts its order.

The active page owns its key gestures. Restrict EDIT + white 1/2 for replacing a take to Global Groove. Retire EDIT + white 5 for Chord once ENV provides direct access. On Scale, Progression and drum lane pages, key gestures edit only the item shown. REC keeps its capture role throughout the live editors. The browser offers named pages, the current voice selector and clickable keys or steps with the same effects.

On Global Groove, SEL auditions a new Lead over the current backing recipe, enabling the unlocked Lead. EDIT + SEL regenerates the whole unlocked band with its current mix. Roll the free drum steps, generated progression slots and melodic figures together. Keep the player's key, tempo, pins, written chords, Hold slots and takes. During live playback, re-enter the first progression slot at the next downbeat on the running clock. Successive gestures before that downbeat select the latest recipe. A scheduled take keeps its turn. A stopped player can prepare a variation for PLAY, and a playing take or set can prepare one for its next return to Live. The existing Lead-page SEL keeps its four-bar timing for edits during a continuous progression.

### Scale and melodic generation

On Global Groove, keep the four performance macros. On Global Scale, the four knobs are Tempo (64–180 BPM), Root, Scale and Swing. K3 selects Major, Natural Minor, Dorian, Mixolydian, Lydian, Phrygian, Locrian, Major Pentatonic, Minor Pentatonic, Custom or Ryukyu. The Ryukyu preset uses intervals of 0, 4, 5, 7 and 11 semitones above the root. In a preset, tap a key for the root or hold EDIT and tap white key 1, 2 or 3 for the original three scales. In Custom, tap a key for the root and use EDIT + any key to toggle that pitch in the scale. Keep the tonic enabled and store intervals relative to it so the pattern transposes with the root. Custom starts with the Dorian intervals and keeps its edits when selecting another preset. The browser uses the root selector and twelve toggle buttons in Custom. Light the selected notes and mark the root.

Scale edits latch at the same four-bar boundary as progression changes. Generate chords from available tones. When the scale cannot supply a supported triad, use an open fifth if available, otherwise the root alone. Written slots keep their literal chords. Version 3 uses the two spare header bytes for the custom interval mask and retains the v2 take stream. Sets that use only the original features can still be saved in the previous format.

Generate bass, chord voicings and pings from scale degrees and the active progression slot. For example, D Dorian includes B natural, so a generated IV chord can be G major and a ping can answer on B. Switching to D natural minor changes that degree to B-flat. Preserve the rhythmic motif while resolving new pitches. Vary controls how much the next phrase differs. SEL on Scale explicitly generates a new four-bar melodic phrase for the unlocked pitched parts.

While stopped, harmonic edits update the preview. While playing live, commit the latest root, scale, progression edits and melodic regeneration together at the next four-bar boundary. Display the pending key beside the sounding key until then. The live phrase starts at bar 1 on entry to Live and repeats every four bars, independently of REC. Tempo changes apply on the next tick and preserve the clock position. Swing applies from the next live bar before capture. Take and Set playback use recorded pitches and ticks. A locked bass keeps its recorded notes even if the live harmony moves. Show its lock indicator so that choice is visible. Locks require a selected take. While auditioning A/B or a Set, editors can preview changes marked “Next live”; apply them on entry to Live. Keep recorded sound and the playback playhead visible separately from that preview.

### Progression editor

DUB-1 lets the player keep a chord they wrote while its harmonic walk supplies the surrounding slots. It also distinguishes the playing slot from the one being edited. Adopt those two ideas in a four-slot loop, one slot per bar, so a full pass fits one JAM-1 capture. The opening vamp can be written as Dm9, Hold, G13, Hold. [DUB-1 v1.6 manual, Chords and Walk pages](https://github.com/sbegueria/fm1-dub/blob/97c320e7c91005d4881f0f76b92bdf722c47228f/docs/MANUAL.md)

On Global Progression, K1 selects the slot, K2 selects Generated / Written / Hold, K3 sets chord quality and K4 sets extension. Tap a keyboard note to write the selected root. Editing root, quality or extension marks that slot Written. Choosing Written with K2 copies the chord currently resolved in that slot, including a held chord. Returning it to Generated releases it to the walk. SEL generates a new progression with a bias toward nearby scale degrees and a return to the tonic. Preserve Written and Hold slots on every pass.

Generated slots follow root and scale. Written chords retain their literal root, quality and extension, which allows borrowed chords. Bass can land on their roots, and chord voicings use their written tones. Other generated melodic notes use the selected scale. Hold sustains the preceding harmony across a bar. At loop entry it inherits the last non-Hold slot in cyclic order, or the tonic triad if all four hold. Show the four chord names, slot type, sounding slot and edit cursor together. For example, writing E♭maj7 into slot 2 and pressing SEL should let the player audition different approaches to that same chord.

### Sixteen-step drum lanes

Use the sixteen **white** keys from F3 through G5, left to right. Each group of four is one beat in a one-bar 4/4 pattern. On Kit, show all five lanes. Press SEQ again to enter Kick, then cycle through the other lanes. In a lane, use K1 for hit density, K2 for accent strength, K3 for variation and K4 for level. Turn ALGORITHM to audition that lane's voice. The initial pattern comes from the generator, so the first visit already shows the rhythm the player hears.

Each step has three states: generated, forced hit or forced rest. A white-key tap flips the displayed hit/rest and pins that result. Further taps flip the pinned value. EDIT + that key releases just that step to generation. SEL generates a fresh candidate for the selected lane, or for all five lanes on Kit. Generation and automatic variation fill only unpinned steps. A forced rest stays silent through fills. Apply the edited pattern on the next bar while live. Multiple edits before that downbeat accumulate in the pending bar. Resolve simultaneous hat hits after applying pins. A pinned hit wins over a generated hit on the other hat. When both have the same priority, play the closed hat; a later closed hit also chokes a ringing open hat. Retain both step settings and mark the suppressed hit on the grid. Step positions follow physical white keys across octave shifts; root entry uses pitch class.

For example, pin Kick step 1 on and step 16 off, then regenerate Kick twice. Both candidates must preserve those steps and leave the other four lanes alone. Indicate generated hits, pinned hits and pinned rests separately on screen. Flash the current step independently of those marks.

### Performance display

Use the FM-1's 240 × 240 display in three bands. The header shows source (Live, A, B or Set), current chord, bar and beat. The center shows the pattern being played: a five-row, sixteen-column drum grid on Kit, a highlighted row in a lane editor, a pitch-and-onset strip for Bass or Pings, or the progression and lit chord tones on Chord. On playback, derive this view from captured events. Keep a playhead over the current step and outline an edited or queued item separately.

Reserve the bottom band for four knob faces aligned with K1–K4. Draw a dim circular track behind each parameter's pointer and filled arc, with the value or choice at its center and the label below. Use ticks for discrete choices. Use shape as well as brightness for selected, pinned and pending states. Show the part's ALGORITHM sound name above the knobs. Refresh the display from sequencer snapshots outside the audio callback. The browser can use more space while retaining the same ordering and symbols.

### Delivery and acceptance

1. Ship navigation and the display frame first. Cycle every button from stopped, live, A/B playback and Set playback. Verify that only explicit transport or source actions affect playback. Verify that HOME never starts or stops the clock.
2. Add scale and progression generation. Compare knob and keyboard entry for D Dorian. Pin a written chord, regenerate its neighbors, change scale during bar 3 and check the sounding chord and note trace on both sides of the phrase boundary.
3. Add drum generation, pins and per-part voices. Verify all sixteen key-to-step positions, repeated SEQ wraparound, isolated lane regeneration, hat choke and independent chord/ping timbres. Test the densest supported phrase against the capture budget and measure display refresh with audio running on the FM-1.
4. Version the native set format for independent voice IDs, live generation settings, seeds, written chords and drum pins. Continue reading v1 takes with their shared keyboard patch and original event timing. Save and reopen a new set and check both the rendered performance and the editable generation state. Keep MIDI export based on the realized notes and timing.

The shared delay division, feedback and per-part sends remain a later Global FX page. Other follow-ups include a phrase-only lock for auditioning a sound over captured notes and selective mutation of a take's last bar.

## Lead part

Lead carries a monophonic four-bar tune. Pings answers in the spaces between its phrases. Give each its own sound, level and enable control so the player can hear Lead alone, Pings alone, or their exchange. Start with Lead off in new and imported sets. Selecting Ryukyu changes the available pitches. The player chooses when to bring in a melody.

### A phrase to play toward

Set the root to C, choose Ryukyu and hold a C chord for four bars. Set Pings Answer to More so it can reply in bar 2. Keep the groove running under this phrase.

| Bar | Lead | Space for the band |
| --- | --- | --- |
| 1 | E4–F4–G4, holding G | Chord leaves the opening attack clear. |
| 2 | Rest | Pings has room for a short answer. |
| 3 | Recall E4–F4, then rise through G4–B4 to C5 | Pings leaves the climb clear. |
| 4 | Let C5 ring into the bar, then breathe | A reply can enter after C5 ends. |

The repeated E–F makes the opening recognizable. The leap from G to B and the final semitone up to C give the second statement somewhere to go. This is an audition example. SEL should find other contours, landing notes and lengths of silence in the same scale.

### ARP controls

From another part, ARP opens **Lead Phrase**. Repeated presses cycle **Lead Phrase → Lead Mix → Pings → Ping Rhythm → Ping Tone**. On either Lead page, white key 1 toggles Lead and ALGORITHM selects its patch. The display shows the enabled state and sound name. Pings keeps its existing controls, including Answer Off and its own ALGORITHM patch. Page selection preserves transport, locks and both enable settings.

| Page | K1 | K2 | K3 | K4 |
| --- | --- | --- | --- | --- |
| Lead Phrase | Range, the available pitch span (1–3 octaves, including the upper tonic) | Leap, from mostly neighboring degrees to wider jumps | Length, from short attacks to sustained notes | Rest, the amount of space between statements |
| Lead Mix | Level | Brightness | Register, shifting the whole line by an octave | Echo send |

**SEL** on either Lead page generates a whole phrase. **EDIT + SEL** keeps bars 1–2 and generates a new ending for bars 3–4. Handle the modified press first. Repeated ending edits use the same opening, including the remaining duration of a note held across the midpoint. With the same harmony and controls, its pitches, onsets, lengths, velocities and rests must match exactly. Show the four-bar contour on one pitch axis, draw held notes to length, and mark the two bars being replaced separately from the playhead. The browser exposes the same controls as **New phrase** and **New ending**.

### How the band follows Lead

Plan the phrase before scheduling accompaniment. First choose a landing note, its octave and its beat in the second half. Give the opening a short motif with explicit pitches, onsets, durations and rests. For the ending, recall some of that motif and change its direction, rhythm or destination. Carry octave information across scale degrees so B4 can resolve upward to C5. In version 5 the opening has a three-note riff. Its first two pitches, spacing and accents recur in the answer. A pivot at the end of the recalled rhythm favors a shared tone of the scale and sounding chord, falling back to the tonic. The closing gesture belongs to the global scale. The first phrase climbs to the upper tonic, while some endings pause near the fourth. Over a G bass, the C Ryukyu line can rise G–B–C. Over a changing D Dorian vamp it can rise B–C–D. New ending varies the second statement. Version 4 retains the chord-based landing until a whole phrase is generated. A root-only Custom scale can still make a phrase through rhythm, rests and octave motion.

Version 6 varies the entrance and rhythm of the opening independently of the answer. The opening figures include a sustained pair, a repeated-note hook, a pickup with a leap and recovery, a descending statement and the syncopated three-note riff. Each ending derives its pitches and accents from that opening. A reprise recalls the original, a sequence moves it by scale degrees, an inversion reverses its intervals, and a fragment keeps the last two attacks with a shorter cadence. The pivot can meet the chord in each case. The opening gate sets the earliest possible answer. A four-bar phrase uses at most 12 events. These choices draw on SoundQuest’s discussions of motif development, the placement of silence, and the contrast between stepwise motion and leaps. [Motif and variations](https://soundquest.jp/quest/melody/melody-mv1/motif-and-variations/), [melody timing](https://soundquest.jp/quest/melody/melody-mv1/melody-timing/), [steps and skips](https://soundquest.jp/quest/melody/melody-mv1/step-or-skip/).

Version 7 gives a riff sixteen bars to develop. Keep the five entrances. In every four-bar pass, recall the first two attacks with their original pitches, spacing and accents. Establish an open landing below the upper tonic, then repeat the same answer with a longer final gate. On the third pass, land on the last eighth of bar three and tie into bar four, leaving space for a reply. On the fourth, approach the upper tonic from below through the global scale. In C Ryukyu the cadence is G–B–C. The pivot in the other statements can follow the sounding chord. A one-note scale develops through articulation, timing and octave motion.

At the default Vary of 64 advance one stage per four-bar pass and return to the first after the fourth. Lower values stretch the cycle and zero holds the current stage. Start live playback and each newly generated opening or ending on the first stage. Keep this position in the transport. Saving a recipe reproduces its first statement, while a captured take reproduces the stage the player heard. Existing v4–v6 sets retain their original generation and timing through mix and ending edits until the player generates a whole phrase.

Lead owns its attacks and sustains even when a bass note or drum fill coincides. Generated Chord skips a stab that would double the opening or landing attack. Generated Pings uses its usual Answer and subdivision rules inside Lead rests, fitting the reply's duration before the next Lead attack. Drums and Bass keep the groove. Recorded and locked parts play their captured events, including overlaps.

When a Lead phrase is present, use at most two softer voices for chords that overlap the melody or its ping replies. Favor the third and seventh of an extended chord, the root and third of a triad, and the available tones of simpler chords. Choose a low inversion that keeps the lower voice close to the previous one, then apply the player's register, inversion and spread. Restore the regular voicing in the gaps. A locked Lead supplies its recorded timing and pitch. With Lead off or locked to silence, keep the regular voicing throughout.

Preview phrase edits immediately while stopped. During live playback, latch the latest phrase, Range, Leap, Length, Rest and harmony together at the next four-bar boundary. A key or scale change remaps the motif while preserving its timing. Vary at zero repeats the phrase. Higher Vary may vary its ending while preserving the opening until the player requests a whole phrase. Global Scale SEL regenerates the unlocked pitched parts together. Lead on/off, patch and mix apply at the next live bar. While auditioning a take or Set, label edits **Next live**.

### Takes, files and verification

Keep the existing Keys lock for Chord and Pings. Assign Groove white key 7 to a separate Lead lock from the selected take (key 6 already selects Live). A locked Lead supplies the actual notes and rests that unlocked accompaniment follows. Locking Lead from a take without Lead recalls silence.

Capture Lead after timing and gate decisions, with its own voice identity and per-bar sound snapshot. Include notes sustained across a capture boundary. Take and Set playback replay those events directly. A v4 set stores the editable opening and ending, or versioned deterministic seeds that reproduce both, plus Lead controls and captured sounds. Read v1–v3 with Lead off. Export Lead as a separate named MIDI track on channel 4, alongside the existing Drums, Bass and Keys tracks.

1. Listen to the same C Ryukyu groove with Pings alone, Lead alone, then both. Check that the opening is recognizable when the ending changes, the upper tonic is reachable, and replies leave the held landing audible.
2. Regenerate the ending twice during bar 3. Compare both opening bars tick for tick, including a sustain into bar 3. Verify the current pass finishes as heard and the latest ending plays in bars 3–4 of the next pass. Repeat with a transposed root and a one-note Custom scale.
3. Capture A, lock its Lead, regenerate the accompaniment and capture B. Compare Lead events and sounds across A, B, save/reopen and MIDI export. Replay v1–v3 fixtures and compare their original audio.
4. Exercise the densest arrangement, capture and USB read on the FM-1. Check the 512-event take budget and 9,000-byte transfer buffer with two full takes. Measure GLO peak load, underruns and display refresh with a sustained Lead and busy drums. Size the editable phrase representation against the measured remaining space.

## Playing the same tune three ways

Capture four bars in A, lock its Lead, and return to Live. On Groove, ALGORITHM selects the band's feel. The browser has a Band feel selector. Apply the choice at the next live downbeat, at the current place in the progression. Each feel supplies bass attacks and gate lengths, a kick and snare pattern, and chord accents. Bass density and sync, drum pins, chord density and the space reserved for Lead still shape the result. Classic uses the original Pulse-driven accompaniment.

| Feel | Bass | Drums | Chord |
| --- | --- | --- | --- |
| Half-time | Hold the root. Place a second attack late in the bar. | Kick on one, main snare on three. | Leave the downbeat open and answer the held bass. |
| Funk | Alternate two short syncopated figures. | Kick accents the riff against a backbeat on two and four. | Clip the offbeat chords, leaving holes for the bass. |
| Four-floor | Offbeat eighths alternating low notes and octaves. | Kick on all four beats, snare on two and four. | Answer on beats two and four. |

### Play an opening and hear a reply

Lead Timing accepts a two- to four-note opening. Start learning with EDIT + REC, play the keys, then press EDIT + REC to use it. Changing pages discards the draft. In the browser use Learn motif, the note buttons, and Use motif or Cancel. Audition the keys while stopped. While running, the band finishes the current phrase. Measure attacks from the first key press and gates from key release, quantize to sixteenths at the tempo when learning started, and fit the opening into two bars. A new attack ends the preceding note. Rest for part of a beat between two short attacks to put that silence in the tune.

Keep the opening's pitches relative to the key, including accidentals. The second half recalls the figure and aims its last note at the harmony. New ending varies that destination or its length. New phrase returns to generated openings. Repeat also applies to a learned phrase. Capture records the pitches and timing actually played.

On Ping Tone, Reply selects Classic, Copy or Reverse. After two Lead attacks, use their pitches and spacing for one reply. Reverse exchanges their pitches. Answer and Division determine when a reply may start. Both notes must fit before the next Lead attack and within the bar. A captured, locked Lead supplies the same input as a live one.

### Give the band a cue

During Live, Groove white key 8 queues Break and key 9 queues Fill. Use the corresponding next-bar buttons in the browser. Take the latest cue on the next downbeat and clear it after one bar. A break leaves the Lead and locked parts playing while generated accompaniment rests. Existing tails ring out. A fill puts snare and clap accents on the final beat and leaves space in the keys. Drum pins still govern the fill. Capturing this passage records the break or fill in its original position.

### Change harmony inside the turnaround

Progression slot **4.3** is an optional written chord beginning on beat three of bar four. With slot 4 set to Em and 4.3 to A7, a D-minor opening can return through Em–A7. The four main slots retain their generated, written and hold choices. A hold across the loop inherits the last sounding chord. Latch the progression at the next four-bar boundary, and resolve bass notes, comping and Lead landing targets against the chord at their attack. Each captured bar stores its own second chord, including when a retrospective capture puts the turnaround in another position.

### Persistence and listening checks

The v9 file wraps the original recipe version, the learned notes, the optional turnaround, per-bar turnaround snapshots and performance controls. Cues are momentary. Their played events travel with the take. Keep the two-take, 512-event-per-take and 9,000-byte transfer limits.

1. Lock A's Lead. Capture each feel at the same tempo, key and patch settings. Compare the bass and snare onsets, and compare every locked Lead attack and release across the takes.
2. Play two short notes a beat apart. Generate a new ending. Listen for the original gap, then let Pings copy the pair and reverse it.
3. Queue a break, then a fill in the following bar. Reopen the capture and export MIDI. Check the silent accompaniment bar, fill positions, and the chord on each side of beat three.
