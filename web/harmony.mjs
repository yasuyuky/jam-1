const notes=["C","C♯","D","E♭","E","F","F♯","G","A♭","A","B♭","B"];
const modes=["Major","Natural minor","Dorian","Mixolydian","Lydian","Phrygian","Locrian","Major pentatonic","Minor pentatonic","Custom","Ryukyu"];
const customScale=modes.indexOf("Custom");
const qualities=["Major","Minor","Diminished","Sus4","Fifth","Root only"];
const extensions=["Triad","7","maj7","9","13"];
const types=["Generated","Written","Hold"];
const el=id=>document.getElementById(id);
function chordName(packed) {
  const quality=["","m","dim","sus4","5","(1)"][(packed>>4)&15];
  const extension=["","7","maj7","9","13"][packed>>8];
  return notes[packed&15]+(quality==="sus4"?extension+quality:quality+extension);
}

export function harmonyEditor(edit,generate,toggleNote) {
  let slot=0, latest;
  const fields=[], slots=[], keys=[];
  const played=Array.from({length:4},()=>{
    const cell=document.createElement("span");
    el("playedSlots").append(cell);
    return cell;
  });
  const tones=notes.map(name=>{
    const key=document.createElement("span");
    key.textContent=name;
    el("chordTones").append(key);
    return key;
  });
  function field(page,control,name,choices,min,max) {
    const row=document.createElement("label");
    const label=document.createElement("span");
    label.textContent=name;
    const input=document.createElement(choices?"select":"input");
    input.setAttribute("aria-label",name);
    const output=document.createElement("output");
    if(choices) {
      choices.forEach((text,i)=>input.add(new Option(text,i)));
      if(choices===modes) input.append(input.options[customScale]);
    } else {
      input.type="range";
      input.min=min;
      input.max=max;
    }
    input.oninput=()=>edit(control,slot,+input.value);
    row.append(label,input,output);
    el(page+"Fields").append(row);
    fields.push({control,input,output,choices});
  }
  field("scale",0,"Tempo",null,64,180);
  field("scale",1,"Root",notes);
  field("scale",2,"Scale",modes);
  field("scale",3,"Swing (ticks)",null,0,12);
  field("progression",4,"Slot type",types);
  field("progression",6,"Chord quality",qualities);
  field("progression",7,"Extension",extensions);
  for(let i=0;i<5;i++) {
    const button=document.createElement("button");
    button.onclick=()=>{slot=i;update(latest);};
    el("chordSlots").append(button);
    slots.push(button);
  }
  for(let pitch=0;pitch<12;pitch++) {
    const key=document.createElement("button");
    key.textContent=notes[pitch];
    key.onclick=()=>{
      if(el("page").value==="scale" && latest?.slots[slot][2]===customScale) toggleNote(pitch);
      else edit(el("page").value==="scale"?1:5,slot,pitch);
    };
    keys.push(key);
    el("pitchKeys").append(key);
  }
  el("generate").onclick=()=>generate(el("page").value==="progression");
  function page() {
    const scale=el("page").value==="scale";
    const progression=el("page").value==="progression";
    el("harmony").hidden=!scale && !progression;
    el("scaleFields").hidden=!scale;
    el("progressionFields").hidden=!progression;
    el("chordSlots").hidden=!progression;
    el("generate").textContent=scale?"Generate phrase":"Generate progression";
    if(latest) update(latest);
  }
  function update(h) {
    if(!h) return;
    latest=h;
    const values=h.slots[slot];
    for(const {control,input,output,choices} of fields) {
      if(control===4) {
        input.options[0].textContent=slot===4?"Off":types[0];
        input.options[1].textContent=slot===4?"On":types[1];
        input.options[2].hidden=input.options[2].disabled=slot===4;
      }
      input.value=values[control];
      if(!choices) output.value=input.value;
      const min=Number(input.min)||0, max=choices?choices.length-1:Number(input.max);
      input.parentElement.style.setProperty("--angle",((choices?input.selectedIndex:Number(input.value)-min)/(max-min)*270)+"deg");
    }
    slots.forEach((b,i)=>{
      b.textContent=i===4 ? "4.3 · "+(h.slots[i][4]?chordName(h.chords[i]):"Off")
        : (i+1)+" · "+chordName(h.chords[i])+" · "+types[h.slots[i][4]];
      b.setAttribute("aria-pressed",String(i===slot));
      b.classList.toggle("sounding",i===h.playhead);
    });
    const custom=el("page").value==="scale" && values[2]===customScale;
    el("customScaleHelp").hidden=!custom;
    keys.forEach((key,i)=>{
      const root=el("page").value==="progression"?values[5]:values[1];
      const included=Boolean(h.mask&(1<<((i-values[1]+12)%12)));
      key.disabled=custom && i===root;
      key.setAttribute("aria-pressed",String(custom?included:root===i));
      key.classList.toggle("in-scale",included);
    });
    const key=notes[h.key&15]+" "+modes[h.key>>4];
    const next=notes[values[1]]+" "+modes[values[2]];
    el("tempo").textContent=values[0]+" BPM · "+key+(next===key?"":" → "+next);
    el("editTiming").textContent=["","Edits apply next phrase","Edits apply on return to Live"][h.pending||0];
    el("soundingChord").value=chordName(h.sounding);
    played.forEach((span,i)=>{
      span.textContent=chordName(h.played[i]);
      span.classList.toggle("current",i===h.playhead);
    });
    const root=h.sounding&15,quality=h.sounding>>4&15,ext=h.sounding>>8;
    const intervals=quality===5?[0]:quality===4?[0,7]:[0,[4,3,3,5][quality],quality===2?6:7];
    if(ext) intervals.push(ext===2?11:10);
    if(ext>=3) intervals.push(ext===4?9:2);
    tones.forEach((key,i)=>{
      key.classList.toggle("active",intervals.includes((i-root+12)%12));
      key.classList.toggle("root",i===root);
    });
  }
  return {page,update};
}


export function performanceView(c) {
  return {
    learning:c.jam_learn_count(),
    lead:Array.from(new Uint8Array(c.memory.buffer,c.jam_lead_view(),64)),
    endingBars:c.jam_lead_ending_bars(),leadOn:Boolean(c.jam_lead_enabled()),slot:c.jam_phrase_slot(),
    customKit:Boolean(c.jam_kit_custom()),
    drums:Array.from({length:5},(_,lane)=>Array.from({length:4},(_,view)=>c.jam_drum_mask(lane,view))),
    pitches:Array.from({length:3},(_,part)=>Array.from({length:16},(_,step)=>c.jam_pitch_step(part,step)))
  };
}
