import {midiFile} from "./midi.mjs";
import {harmonyEditor} from "./harmony.mjs";
import {connect} from "./usb.mjs";
import {frontPanel} from "./panel.mjs";
import {bootPanel,readPanel,readEditor} from "./panel-state.mjs";

const el=id=>document.getElementById(id);
const storageKey="jam-1.fm1.set";
const seed=crypto.getRandomValues(new Uint32Array(1))[0];
let stored, panelQueue=Promise.resolve();
try {
  const encoded=localStorage.getItem(storageKey);
  if(encoded && encoded.length <= 12000) stored=Uint8Array.from(atob(encoded),c=>c.charCodeAt(0));
} catch { /* The panel can still play when browser storage is unavailable. */ }
const displayPanel=frontPanel((cmd,arg,value)=>{
  // Preserve down/up and modifier order even while the first gesture starts the audio worklet.
  panelQueue=panelQueue.then(()=>request(cmd,arg,value)).catch(e=>{el("panel-status").textContent=e.message;});
});
function openLinkedEditor() {
  if(location.hash==="#set-title" || location.hash==="#jam-title")
    document.querySelector(location.hash).closest("details").open=true;
}
openLinkedEditor();
window.addEventListener("hashchange",openLinkedEditor);
// Keep ordinary page scrolling until the player focuses a numeric control.
let wheelKnob, wheelDirection, wheelTime;
document.addEventListener("wheel",event=>{
  const input=event.target;
  if(event.ctrlKey || input!==document.activeElement || input.type!=="range" || !event.deltaY) return;
  event.preventDefault();
  const direction=Math.sign(-event.deltaY), elapsed=event.timeStamp-wheelTime;
  const continuing=wheelKnob===input && wheelDirection===direction && input.max-input.min>=32;
  const steps=continuing && elapsed<=45?4:continuing && elapsed<=100?2:1;
  wheelKnob=input;
  wheelDirection=direction;
  wheelTime=event.timeStamp;
  input.stepUp(steps*direction);
  input.dispatchEvent(new Event("input",{bubbles:true}));
},{passive:false});
document.addEventListener("focusout",()=>{wheelKnob=null;});
const moduleReady=WebAssembly.compileStreaming(fetch("jam.wasm"));
let ctx,node,starting,port,io=false,seq=0,state=[0,0,0,-1,-2,-1,0,0,0,0,104,2,32,72,64,28];
const pending=new Map();
const errors=["OK","Four complete bars are needed.","Both take slots are full.","Too many events in this take.","Choose a recorded take first.","Stop playback first.","Invalid or unsupported set.","The selected parts are locked."];
const partPages={
  mixer:["Global Mixer"],chord:["Chord","Voicing","Chord tone"],pings:["Lead Phrase","Lead Mix","Pings","Ping Rhythm","Ping Tone","Lead Timing"],
  bass:["Bass","Riff","Bass tone"],drums:["Kit","Kick","Snare","Open hat","Closed hat","Clap"]
};
const pageStarts={mixer:18,chord:0,pings:3,bass:8,drums:11};
let schema,partValues=[],visual,endingEdit=false;
function cstring(c,p) {
  const bytes=new Uint8Array(c.memory.buffer,p);
  return new TextDecoder().decode(bytes.subarray(0,bytes.indexOf(0)));
}
function addControl(page,cmd,i,label,value,choices,min=0,max=127) {
  const row=document.createElement("label");
  const title=document.createElement("span");
  title.textContent=label;
  title.id=page+"Label"+i;
  const input=document.createElement(choices?"select":"input");
  input.setAttribute("aria-labelledby",title.id);
  const output=document.createElement("output");
  if(choices) {
    choices.forEach((name,index)=>input.add(new Option(name,index+min)));
  } else {
    input.type="range";
    input.min=min;
    input.max=max;
    output.value=value;
  }
  input.value=value;
  input.oninput=()=>{
    const next=Number(input.value);
    if(!choices) output.value=next;
    run(()=>request(cmd,i,next));
  };
  row.append(title,input,output);
  row.dataset.control=i;
  row.style.setProperty("--angle",((value-min)/(max-min)*270)+"deg");
  el(page+"Controls").append(row);
}
["Pulse","Energy","Vary","Echo"].forEach((name,i)=>addControl("jam","knob",i,name,state[12+i]));
function editorIndex() {
  const page=el("page").value, sub=Number(el("subpage").value);
  return page==="pings" && sub===5 ? 17 : pageStarts[page]+sub;
}
function buildPartPage() {
  el("partControls").replaceChildren();
  if(!schema || !partPages[el("page").value]) return;
  const c=schema, page=editorIndex();
  const knobs=el("page").value==="mixer"?[0,1,2,3,-1]:[-1,0,1,2,3];
  for(const knob of knobs) {
    const i=c.jam_page_control(page,knob);
    if(i<0) continue;
    const name=cstring(c,c.jam_control_name(i));
    const min=c.jam_control_min(i),max=c.jam_part_max(i);
    let choices;
    if(cstring(c,c.jam_control_choice(i,min)))
      choices=Array.from({length:max-min+1},(_,v)=>cstring(c,c.jam_control_choice(i,v+min)));
    addControl("part","partKnob",i,name,partValues[i]??c.jam_part_value(i),choices,min,max);
  }
}
moduleReady.then(module=>{
  schema=new WebAssembly.Instance(module).exports;
  bootPanel(schema,seed,stored);
  const feel=schema.jam_page_control(19,-1);
  for(let i=0;i<=schema.jam_part_max(feel);i++)
    el("bandFeel").add(new Option(cstring(schema,schema.jam_control_choice(feel,i)),i));
  el("bandFeel").onchange=()=>run(()=>request("partKnob",feel,Number(el("bandFeel").value)));
  buildPartPage();
  const initial=readEditor(schema);
  update(initial.state,initial.name,initial.parts);
  harmony.update(initial.harmony);
  visual=initial.visual;
  drawPerformance();
  displayPanel(readPanel(schema,100),initial.state);
  el("instrument").disabled=false;
  el("feedback").textContent="Ready to play.";
}).catch(error=>{el("panel-status").textContent=el("feedback").textContent=error.message;});
const harmony=harmonyEditor(
  (control,slot,value)=>run(()=>request("global",[control,slot],value)),
  progression=>run(()=>request("generate",Number(progression))),
  pitch=>run(()=>request("scaleNote",pitch))
);
function showControlPage() {
  harmony.page();
  const page=el("page").value, names=partPages[page];
  el("jamControls").hidden=page!=="jam";
  el("grooveGenerate").hidden=page!=="jam";
  el("partControls").hidden=!names;
  el("subpageField").hidden=!names || names.length===1;
  el("subpage").replaceChildren();
  if(names) names.forEach((name,i)=>el("subpage").add(new Option(name,i)));
  changeSubpage();
}
function changeSubpage() {
  buildPartPage();
  const page=el("page").value;
  el("drumEditor").hidden=page!=="drums";
  const lead=page==="pings" && (Number(el("subpage").value)<2 || Number(el("subpage").value)===5);
  el("leadEditor").hidden=!lead;
  el("learnEditor").hidden=!lead || Number(el("subpage").value)!==5;
  if(el("learnEditor").hidden && visual?.learning>=0) run(()=>request("learnCancel"));
  el("pitchStrip").hidden=page!=="bass" && (page!=="pings" || lead);
  el("chordOverview").hidden=page!=="chord" && page!=="jam";
  el("releasePin").hidden=Number(el("subpage").value)===0;
  for(const [lane,row] of Array.from(el("drumGrid").children).entries())
    row.firstChild.setAttribute("aria-pressed",String(page==="drums" && lane+1===Number(el("subpage").value)));
  drawPerformance();
}
const lanes=["Kick","Snare","Open hat","Closed hat","Clap"];
const drumCells=[];
lanes.forEach((name,lane)=>{
  const row=document.createElement("div");
  row.className="drum-row";
  const title=document.createElement("button");
  title.textContent=name;
  title.onclick=()=>{el("subpage").value=lane+1;changeSubpage();};
  row.append(title);
  drumCells[lane]=[];
  for(let step=0;step<16;step++) {
    const cell=document.createElement("button");
    cell.onclick=()=>{
      if(Number(el("subpage").value)!==lane+1) {
        el("subpage").value=lane+1;
        changeSubpage();
      }
      run(()=>request("drumStep",[lane,step],el("releasePin").getAttribute("aria-pressed")==="true"));
    };
    cell.setAttribute("aria-label",name+" step "+(step+1));
    drumCells[lane].push(cell);
    row.append(cell);
  }
  el("drumGrid").append(row);
});
el("releasePin").onclick=()=>{
  const b=el("releasePin");
  b.setAttribute("aria-pressed",String(b.getAttribute("aria-pressed")!=="true"));
};
el("rollDrums").onclick=()=>run(()=>request("drumGenerate",Number(el("subpage").value)-1));
el("subpage").onchange=changeSubpage;
el("leadOn").onclick=()=>run(()=>request("leadToggle"));
el("learn").onclick=()=>run(()=>request(visual?.learning>=0?"learnFinish":"learnBegin"));
el("cancelLearn").onclick=()=>run(()=>request("learnCancel"));
for(let note=53;note<=79;note++) {
  const key=document.createElement("button");
  key.textContent=["C","C♯","D","E♭","E","F","F♯","G","A♭","A","B♭","B"][note%12]+(Math.floor(note/12)-1);
  const press=(down,event)=>run(()=>request("learnKey",[note,down],Math.floor(event.timeStamp)));
  key.onpointerdown=event=>{key.setPointerCapture(event.pointerId);press(1,event);};
  key.onpointerup=key.onpointercancel=event=>press(0,event);
  key.onkeydown=event=>{
    if((event.key===" " || event.key==="Enter") && !event.repeat) {event.preventDefault();press(1,event);}
  };
  key.onkeyup=event=>{if(event.key===" " || event.key==="Enter") {event.preventDefault();press(0,event);}};
  el("motifKeys").append(key);
}
for(const [id,ending] of [["newPhrase",false],["newEnding",true]])
  el(id).onclick=()=>{endingEdit=ending;run(()=>request("leadGenerate",Number(ending)));};
function drawPerformance() {
  if(!visual) return;
  const step=state[0]?Math.floor(state[2]/24):-1;
  const page=el("page").value;
  el("kitStatus").hidden=page!=="drums" || Number(el("subpage").value)!==0 || !visual.customKit;
  el("partTiming").hidden=!partPages[page] || page==="mixer" || state[3]===-1;
  if(el("page").value==="drums")
    drumCells.forEach((row,l)=>row.forEach((cell,i)=>{
      const [heard,preview,pins,hits]=visual.drums[l],bit=1<<i;
      cell.textContent=pins&bit?(hits&bit?"●":"×"):preview&bit?"•":"";
      cell.classList.toggle("sounding",Boolean(heard&bit));
      cell.classList.toggle("cursor",i===step);
      cell.setAttribute("aria-pressed",String(Boolean(preview&bit)));
    }));
  if(!el("leadEditor").hidden) {
    const count=visual.learning;
    el("learn").textContent=count>=0?"Use motif":"Learn motif";
    el("learn").disabled=count>=0 && count<2;
    el("cancelLearn").hidden=el("motifKeys").hidden=count<0;
    el("learnCount").value=count<0?"":count+" / 4 notes";
    const button=el("leadOn");
    button.textContent=visual.leadOn?"Lead on":"Lead off";
    button.setAttribute("aria-pressed",String(visual.leadOn));
    const canvas=el("leadContour"),g=canvas.getContext("2d"),w=canvas.width/64;
    g.clearRect(0,0,canvas.width,canvas.height);
    visual.lead.forEach((note,i)=>{
      if(i%16===0) {g.fillStyle="#b8afa5";g.fillRect(i*w,0,1,66);}
      if(note) {g.fillStyle="#201d1a";g.fillRect(i*w,62-(note-48)*0.78,w,4);}
    });
    g.fillStyle="#9e302e";
    for(let bar=0;bar<4;bar++)
      if(!endingEdit || (visual.endingBars & (1<<bar))) g.fillRect(bar*16*w,70,16*w,3);
    if(step>=0) {g.fillStyle="#288080";g.fillRect((visual.slot*16+step)*w,0,2,67);}
  }
  if(!el("pitchStrip").hidden) {
    const row={bass:0,chord:1,pings:2}[el("page").value];
    const canvas=el("pitchStrip"),g=canvas.getContext("2d");
    g.clearRect(0,0,canvas.width,canvas.height);
    const notes=visual.pitches[row];
    notes.forEach((n,i)=>{
      g.fillStyle=i===step?"#9e302e":"#dcd5cc";
      g.fillRect(i*25,0,i===step?3:1,60);
      if(n) {g.fillStyle="#201d1a";g.fillRect(i*25,56-(n%24)*2,22,4);}
    });
  }
}
el("page").onchange=showControlPage;
window.addEventListener("pageshow",showControlPage);
showControlPage();
for(const [i,label] of ["Drums","Bass","Keys","Lead"].entries()) {
  const row=document.createElement("label");
  row.innerHTML='<input type="checkbox" disabled> ';
  row.append(label);
  row.firstChild.onchange=()=>run(()=>action(3,i===3?4:i));
  el("locks").append(row);
}
function update(s,name,parts=partValues) {
  partValues=parts;
  state=s;
  const [playing,bar,tick,mode,queued,source,locked,used,dirty,count,bpm,root]=s;
  const sources={"-1":"Live",0:"Take A",1:"Take B",2:"Set"};
  el("sourceMode").value=sources[mode]+(queued===-2?"":" → "+sources[queued]);
  el("bar").value=String(bar).padStart(3,"0");
  el("beat").value=playing?(1+Math.floor(tick/96))+" / 4":"– / 4";
  el("play").textContent=playing?"Stop":"Play";
  el("break").disabled=el("fill").disabled=!playing || mode!==-1 || queued>=0;
  if(schema) el("bandFeel").value=parts[schema.jam_page_control(19,-1)]??0;
  if(document.activeElement!==el("name")) el("name").value=name;
  el("order").textContent=s.slice(16).map(x=>x?"B":"A").join(" ")||"—";
  ["a","b"].forEach((id,i)=>{
    const b=el(id),slot=String.fromCharCode(65+i);
    b.textContent=(queued===i?"Next · ":"Take ")+slot+((dirty>>i)&1?" *":"");
    b.disabled=!(used&(1<<i));
    b.setAttribute("aria-pressed",String(mode===i));
    el("add"+slot).disabled=playing || b.disabled;
  });
  el("locks").querySelectorAll("input").forEach((c,i)=>{c.disabled=source<0;c.checked=Boolean(locked&(1<<(i===3?4:i)));});
  for(const group of el("knobs").children) {
    const values=group.id==="jamControls"?s.slice(12,16):parts;
    for(const row of group.children) {
      const input=row.children[1];
      if(document.activeElement!==input) input.value=values[row.dataset.control];
      if(input.type==="range") row.lastChild.value=input.value;
      const min=Number(input.options?input.options[0].value:input.min);
      const max=Number(input.options?input.options[input.options.length-1].value:input.max);
      row.style.setProperty("--angle",((Number(input.value)-min)/(max-min)*270)+"deg");
    }
  }
  el("live").disabled=mode===-1 && queued===-2;
  el("live").setAttribute("aria-pressed",String(mode===-1));
  el("live").textContent=queued===-1?"Jam on next bar":"Return to jam";
  el("undo").disabled=playing || !count;
  el("orderPlay").disabled=playing || !count;
  el("save").disabled=!used && !dirty;
  el("midi").disabled=!count;
  el("replace").hidden=used!==3;
  el("read").disabled=!port || io || playing;
  el("send").disabled=!port || io || (!used && !dirty);
  el("open").disabled=!!playing;
}
async function engine() {
  if (!ctx) ctx=new AudioContext({sampleRate:44100});
  await ctx.resume();
  if(!starting) starting=(async()=>{
    const module=await moduleReady;
    await ctx.audioWorklet.addModule("worklet.mjs");
    node=new AudioWorkletNode(ctx,"jam-1",{outputChannelCount:[2],processorOptions:{module,seed,stored}});
    node.port.onmessage=({data})=>{
      if(data.state) {
        displayPanel(data.panel,data.state);
        if(data.stored) {
          try { localStorage.setItem(storageKey,btoa(String.fromCharCode(...data.stored))); }
          catch { run(()=>request("saveFailed"),"panel-status"); }
        }
        update(data.state,data.name,data.parts);
        harmony.update(data.harmony);
        visual=data.visual;
        drawPerformance();
      }
      else { const p=pending.get(data.id); pending.delete(data.id); if(p) p(data); }
    };
    node.connect(ctx.destination);
  })().catch(error=>{starting=null;throw error;});
  await starting;
}
async function request(cmd,arg,value,file) {
  await engine();
  const id=++seq;
  const response=new Promise(resolve=>pending.set(id,resolve));
  node.port.postMessage({id,cmd,arg,value,file});
  const reply=await response;
  if(reply.result===1 && reply.capture) {
    const bar=reply.capture.bar;
    throw Error("Capture ready in "+(bar?5-bar:4)+" bars.");
  }
  if(reply.result) throw Error(errors[reply.result]);
  return reply.bytes ?? reply.capture;
}
function run(fn,output="feedback") {
  return Promise.resolve().then(fn).catch(e=>{el(output).textContent=e.message;});
}
async function action(cmd,value=-1) { await request("action",cmd,value); }
function button(id,fn,output) { el(id).onclick=()=>run(fn,output); }
button("play",async()=>{await action(0);el("feedback").textContent=state[0]?"Playing.":"Stopped.";});
for(const [id,cue] of [["break",1],["fill",2]])
  button(id,async()=>{await action(7,cue);el("feedback").textContent=(cue===1?"Break":"Fill")+" queued for the next bar.";});
for(const [id,band] of [["rollLead",false],["rollBand",true]]) {
  button(id,async()=>{
    await action(6,Number(band));
    const what=band?"Band variation":"Lead riff";
    el("feedback").textContent=state[3]!==-1 || state[4]>=0 ? what+" ready for Live."
      : state[0] ? what+" starts at bar "+(state[1]+1)+"." : what+" ready. Press Play.";
  });
}
async function capture(slot) {
  const take=await request("capture",slot);
  const label=take.slot===0?"A":"B";
  el("feedback").textContent="Captured "+label+" · bars "+(take.bar-4)+"–"+(take.bar-1)+".";
}
button("capture",()=>capture(-1));
for(const [i,id] of ["a","b"].entries()) {
  button(id,()=>action(2,i));
  button("add"+id.toUpperCase(),()=>action(4,i));
  button("replace"+id.toUpperCase(),()=>capture(i));
}
button("undo",()=>action(4,-1)); button("orderPlay",()=>action(5)); button("live",()=>action(2,-1));
el("name").onchange=()=>{const value=el("name").value;run(()=>request("name",0,value));};
function download(bytes,ext,type) {
  const a=document.createElement("a"),url=URL.createObjectURL(new Blob([bytes],{type}));
  a.href=url;
  a.download=(el("name").value.toLowerCase().replace(/[^a-z0-9]+/g,"-").replace(/^-|-$/g,"")||"jam-set")+"."+ext;
  a.click();setTimeout(()=>URL.revokeObjectURL(url),10000);
}
button("save",async()=>{download(await request("save"),"jam1","application/octet-stream");await request("saved");el("transfer").textContent="Set downloaded.";}, "transfer");
button("midi",async()=>{download(midiFile(await request("save")),"mid","audio/midi");el("transfer").textContent="MIDI downloaded.";}, "transfer");
button("open",()=>el("file").click());
el("file").onchange=()=>run(async()=>{
  const f=el("file").files[0];
  el("file").value="";
  if(!f) return;
  if(f.size>9000) throw Error(errors[6]);
  await request("open",0,0,new Uint8Array(await f.arrayBuffer()));
  el("transfer").textContent="Opened "+f.name+".";
},"transfer");
async function transaction(f) {
  if(io) return;
  io=true;el("connect").disabled=true;
  update(state,el("name").value);
  try {await f();}
  finally {io=false;el("connect").disabled=false;update(state,el("name").value);}
}
async function readDevice() {
  const file=await port.read();
  await request("open",0,0,file);
  el("transfer").textContent="Set read from FM-1.";
}
button("connect",()=>transaction(async()=>{
  port=await connect();
  el("device").textContent=port.output.name;
  if(!state[0] && !state[7]) await readDevice();
}),"transfer");
button("read",()=>transaction(readDevice),"transfer");
button("send",()=>transaction(async()=>{
  const file=await request("save");
  await port.send(file);
  el("transfer").textContent="Set saved on FM-1.";
}),"transfer");
