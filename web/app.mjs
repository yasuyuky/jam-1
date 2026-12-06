import {midiFile} from "./midi.mjs";
import {connect} from "./usb.mjs";

const el=id=>document.getElementById(id);
const moduleReady=WebAssembly.compileStreaming(fetch("jam.wasm"));
let ctx,node,starting,port,io=false,seq=0,state=[0,0,0,-1,-2,-1,0,0,0,0,104,2,32,72,64,28];
const pending=new Map();
const errors=["OK","Four complete bars are needed.","Both take slots are full.","Too many events in this take.","Choose a recorded take first.","Stop playback first.","Invalid or unsupported set."];
const partControls=[
  ["Sound",0,["Auto","Clav","EP","Organ","Synth"]], ["Tone",78],
  ["Answer",1,["Off","Auto","More","Most"]], ["Echo",28], ["Level",88], ["Accent",82],
  ["Level",104], ["Tone",55], ["Level",100], ["Hats",0,["Auto","Closed","Open"]]
];
// Indices follow the part-control enum in jam.h.
const layouts={chord:[0,1,4,3],pings:[2,5],bass:[6,7],drums:[8,9]};
let partValues=partControls.map(([,value])=>value);
function addControl(page,cmd,i,label,value,choices) {
  const row=document.createElement("label");
  const title=document.createElement("span");
  title.textContent=label;
  title.id=page+"Label"+i;
  const input=document.createElement(choices?"select":"input");
  input.setAttribute("aria-labelledby",title.id);
  const output=document.createElement("output");
  if(choices) {
    choices.forEach((name,index)=>input.add(new Option(name,index)));
  } else {
    input.type="range";
    input.min=page==="pings" && label==="Accent"?1:0;
    input.max=127;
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
  el(page+"Controls").append(row);
}
["Pulse","Energy","Vary","Echo"].forEach((name,i)=>addControl("jam","knob",i,name,state[12+i]));
for(const [page,indices] of Object.entries(layouts)) {
  const group=document.createElement("div");
  group.id=page+"Controls";
  el("knobs").append(group);
  for(const i of indices) {
    const [label,value,choices]=partControls[i];
    addControl(page,"partKnob",i,label,value,choices);
  }
}
function showControlPage() {
  for(const group of el("knobs").children)
    group.hidden=group.id!==el("page").value+"Controls";
}
el("page").onchange=showControlPage;
window.addEventListener("pageshow",showControlPage);
showControlPage();
for(const [i,label] of ["Drums","Bass","Keys"].entries()) {
  const row=document.createElement("label");
  row.innerHTML='<input type="checkbox" disabled> ';
  row.append(label);
  row.firstChild.onchange=()=>run(()=>action(3,i));
  el("locks").append(row);
}
function update(s,name,parts=partValues) {
  partValues=parts;
  state=s;
  const [playing,bar,tick,mode,queued,source,locked,used,dirty,count,bpm,root]=s;
  el("bar").value=String(bar).padStart(3,"0");
  el("beat").value=playing?(1+Math.floor(tick/96))+" / 4":"– / 4";
  el("play").textContent=playing?"Stop":"Play";
  el("tempo").textContent=bpm+" BPM · "+["C","C♯","D","E♭","E","F","F♯","G","A♭","A","B♭","B"][root]+" Dorian";
  if(document.activeElement!==el("name")) el("name").value=name;
  el("order").textContent=s.slice(16).map(x=>x?"B":"A").join(" ")||"—";
  ["a","b"].forEach((id,i)=>{
    const b=el(id),slot=String.fromCharCode(65+i);
    b.textContent=(queued===i?"Next · ":"Take ")+slot+((dirty>>i)&1?" *":"");
    b.disabled=!(used&(1<<i));
    b.setAttribute("aria-pressed",String(playing && mode===i));
    el("add"+slot).disabled=playing || b.disabled;
  });
  el("locks").querySelectorAll("input").forEach((c,i)=>{c.disabled=source<0;c.checked=Boolean(locked&(1<<i));});
  for(const group of el("knobs").children) {
    const values=group.id==="jamControls"?s.slice(12,16):parts;
    for(const row of group.children) {
      const input=row.children[1];
      if(document.activeElement!==input) input.value=values[row.dataset.control];
      if(input.type==="range") row.lastChild.value=input.value;
    }
  }
  el("live").disabled=source<0;
  el("live").textContent=queued===-1?"Jam on next bar":"Return to jam";
  el("undo").disabled=playing || !count;
  el("orderPlay").disabled=playing || !count;
  el("save").disabled=!used;
  el("midi").disabled=!count;
  el("replace").hidden=used!==3;
  el("read").disabled=!port || io || playing;
  el("send").disabled=!port || io || !used;
  el("open").disabled=!!playing;
}
async function engine() {
  if (!ctx) ctx=new AudioContext({sampleRate:44100});
  await ctx.resume();
  if(!starting) starting=(async()=>{
    const module=await moduleReady;
    await ctx.audioWorklet.addModule("worklet.mjs");
    const seed=crypto.getRandomValues(new Uint32Array(1))[0];
    node=new AudioWorkletNode(ctx,"jam-1",{outputChannelCount:[2],processorOptions:{module,seed}});
    node.port.onmessage=({data})=>{
      if(data.state) update(data.state,data.name,data.parts);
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
