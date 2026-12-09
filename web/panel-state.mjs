import {performanceView} from "./harmony.mjs";

export function bootPanel(core, seed, stored) {
  core.jam_init();
  let loaded = false;
  if (stored?.length && stored.length <= 9000) {
    new Uint8Array(core.memory.buffer, core.file_ptr(), stored.length).set(stored);
    loaded = !!core.restore(stored.length);
  }
  if (!loaded) core.jam_mix_seed(seed);
  core.panel_init();
}

function label(core, pointer) {
  const bytes = new Uint8Array(core.memory.buffer, pointer, 64);
  return String.fromCharCode(...bytes.subarray(0, bytes.indexOf(0)));
}

export function readPanel(core, ms) {
  const changed = core.panel_frame(ms);
  return {
    pixels: changed ? new Uint8Array(core.memory.buffer, core.panel_screen(), 240 * 240 * 2).slice() : null,
    title: label(core, core.panel_title()), message: label(core, core.panel_message()),
    buttons: core.panel_button_leds(), keys: core.panel_key_leds()
  };
}

export function readEditor(c) {
  const state=Array.from({length:16+c.status(9)},(_,i)=>c.status(i));
  const parts=[];
  for(let i=0;c.jam_part_value(i)>=0;i++) parts.push(c.jam_part_value(i));
  const visual=performanceView(c);
  const harmony={
    mask:c.jam_edit_mask(),
    slots:Array.from({length:5},(_,slot)=>Array.from({length:8},(_,i)=>c.jam_global_value(i,slot))),
    chords:Array.from({length:5},(_,i)=>c.jam_chord_info(i)),
    played:Array.from({length:4},(_,i)=>c.jam_played_chord(i)),
    pending:c.jam_harmony_pending(),sounding:c.jam_chord_info(-1),key:c.jam_sounding_key(),playhead:c.jam_phrase_slot()
  };
  return {state,parts,harmony,visual,name:label(c,c.set_name())};
}
