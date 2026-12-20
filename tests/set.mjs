import test from "node:test";
import assert from "node:assert/strict";
import {readFile, mkdtemp, rm} from "node:fs/promises";
import {tmpdir} from "node:os";
import {join} from "node:path";
import {spawn, execFileSync} from "node:child_process";
import {createInterface} from "node:readline";
import {SetPort} from "../web/usb.mjs";
import {midiFile} from "../web/midi.mjs";
import {bootPanel,readPanel} from "../web/panel-state.mjs";

const host = new URL("../build/jam-host",import.meta.url).pathname;
const temp = await mkdtemp(join(tmpdir(),"jam-set-"));
execFileSync(host,["--demo",temp]);
const reference = new Uint8Array(await readFile(join(temp,"evening-jam.jam1")));
const referenceAudio = (await readFile(join(temp,"evening-jam.wav"))).subarray(44);
await rm(temp,{recursive:true});
const module = await WebAssembly.compile(await readFile(new URL("../build/web/jam.wasm",import.meta.url)));

test("FM-1 panel gestures drive the LCD, lights and audio in the same instrument",()=>{
  const c=new WebAssembly.Instance(module).exports;
  bootPanel(c,123);
  const groove=readPanel(c,100);
  assert.equal(groove.title,"GROOVE 1/4");
  assert.equal(groove.buttons,1<<6);
  assert.equal(groove.pixels.length,240*240*2);
  assert.ok(groove.pixels.some(Boolean));
  c.panel_input(1<<6,0,110); // HOME, then choose F3 and turn K1 on Scale.
  c.panel_input(0,1,120);
  c.panel_input(0,0,130);
  c.panel_turn(3,1,140);
  const scale=readPanel(c,200);
  assert.equal(scale.title,"SCALE 2/4");
  assert.notDeepEqual(scale.pixels,groove.pixels);
  assert.ok(scale.keys & 1);
  assert.equal(c.status(11),5);
  assert.equal(c.status(10),105);
  c.panel_input(1<<10,0,210);
  c.panel_input(0,0,220);
  assert.ok(readPanel(c,300).buttons & (1<<10));
  const samples=new Int32Array(c.memory.buffer,c.audio_ptr(),512);
  for(let i=0;i<20;i++) c.render(256);
  assert.ok(samples.some(Boolean));
  c.panel_turn(7,-32,350);
  c.render(256);
  assert.ok(samples.every(v=>v===0));
});

test("SELECT scrolls within the active page group during playback",()=>{
  const c=new WebAssembly.Instance(module).exports;
  bootPanel(c,123,reference);
  let ms=100;
  function press(buttons) {
    c.panel_input(buttons,0,ms++);
    c.panel_input(0,0,ms++);
  }
  function turn(delta) { c.panel_turn(0,delta,ms++); }
  function title() { return readPanel(c,ms+=100).title; }

  press(1<<10); // Play, then queue take A on Groove.
  c.panel_input(0,1,ms++);
  c.panel_input(0,0,ms++);
  const transport=()=>Array.from({length:7},(_,i)=>c.status(i));
  const playing=transport();
  const groups=[
    [2,["CHORD 1/3","VOICING 2/3","CHORD TONE 3/3"]],
    [8,["LEAD PHRASE 1/6","LEAD MIX 2/6","PINGS 3/6","PING RHYTHM 4/6","PING TONE 5/6","LEAD TIMING 6/6"]],
    [3,["BASS 1/3","BASS RIFF 2/3","BASS TONE 3/3"]],
    [9,["DRUM KIT 1/6","KICK 2/6","SNARE 3/6","OPEN HAT 4/6","CLOSED HAT 5/6","CLAP 6/6"]],
    [6,["GROOVE 1/4","SCALE 2/4","PROGRESSION 3/4","MIXER 4/4"]]
  ];
  for(const [button,pages] of groups) {
    press(1<<button);
    assert.equal(title(),pages[0]);
    for(const page of [...pages].reverse()) {
      turn(-1);
      assert.equal(title(),page);
    }
    turn(pages.length+1);
    assert.equal(title(),pages[1]);
    turn(-pages.length-2);
    assert.equal(title(),pages.at(-1));
    turn(1);
    assert.equal(title(),pages[0]);
  }
  assert.deepEqual(transport(),playing);
  press(1<<10);
  press((1<<4)|(1<<9)); // EDIT + SEQ opens the single-page Set editor.
  turn(-1);
  assert.equal(title(),"SET");
});

test("drum black keys select the lane for white-key steps",()=>{
  const c=new WebAssembly.Instance(module).exports;
  bootPanel(c,123);
  let ms=100;
  function tap(buttons,keys=0) {
    c.panel_input(buttons,keys,ms++);
    c.panel_input(0,0,ms++);
  }
  const black=[1,3,5,8,10];
  const titles=["KICK 2/6","SNARE 3/6","OPEN HAT 4/6","CLOSED HAT 5/6","CLAP 6/6"];
  tap(1<<9); // SEQ opens Kit.
  for(const lane of [4,0,2,1,3]) {
    tap(0,1<<black[lane]);
    const panel=readPanel(c,ms+=100);
    assert.equal(panel.title,titles[lane]);
    assert.ok(panel.keys & (1<<black[lane]));
    assert.equal(c.jam_drum_mask(lane,2),0);
  }

  // Select Snare and pin step 16 in the same scan, then pin step 1 on Kick.
  tap(0,(1<<black[1])|(1<<26));
  tap(0,1<<black[0]);
  tap(0,1);
  assert.equal(c.jam_drum_mask(0,2),1);
  assert.equal(c.jam_drum_mask(1,2),1<<15);
  assert.equal(c.jam_drum_mask(3,2),0);
  tap(1<<4,(1<<black[1])|(1<<26)); // EDIT releases the selected step.
  assert.equal(c.jam_drum_mask(1,2),0);
  assert.equal(c.jam_drum_mask(0,2),1);
  tap(1<<9);
  assert.equal(readPanel(c,ms+=100).title,"OPEN HAT 4/6");
});

test("EDIT + SEQ arranges a loaded set and panel SAVE restores that order on the next boot",()=>{
  const c=new WebAssembly.Instance(module).exports;
  bootPanel(c,1,reference);
  const tap=(button,keys=0)=>{ c.panel_input(button,keys,200); c.panel_input(0,0,210); };
  c.panel_input(1<<4,0,110);
  c.panel_input((1<<4)|(1<<9),0,120);
  c.panel_input(0,0,130);
  assert.equal(readPanel(c,150).title,"SET");
  tap(1<<11); // REC removes the last take, and the second white key appends B.
  tap(0,1<<2);
  assert.equal(c.status(19),1);
  tap(1<<7);
  const saved=new Uint8Array(c.memory.buffer,c.file_ptr(),c.panel_take_save()).slice();
  assert.equal(c.panel_take_save(),0);
  assert.ok(saved.length);
  const next=new WebAssembly.Instance(module).exports;
  bootPanel(next,2,saved);
  assert.deepEqual(snapshot(next),saved);
  tap(1<<10);
  tap(1<<7);
  assert.equal(c.panel_take_save(),0);
});

function browserEngine() {
  const c=new WebAssembly.Instance(module).exports;
  c.jam_init();
  return c;
}
function load(c,file) {
  new Uint8Array(c.memory.buffer,c.file_ptr(),file.length).set(file);
  return c.restore(file.length);
}
function snapshot(c) {
  const n=c.snapshot();
  return new Uint8Array(c.memory.buffer,c.file_ptr(),n).slice();
}

function checksum(file) {
  const view=new DataView(file.buffer,file.byteOffset,file.byteLength);
  view.setUint32(8,file.length,true);
  let crc=0xffffffff;
  for(const byte of file.subarray(0,-4)) {
    crc^=byte;
    for(let bit=0;bit<8;bit++) crc=(crc>>>1)^((crc&1)?0xedb88320:0);
  }
  view.setUint32(file.length-4,~crc,true);
  return file;
}

test("v1 keyboard take keeps its notes and patch when opened and upgraded",()=>{
  const c=browserEngine();
  const legacy=new Uint8Array(72+60+2+8+4);
  legacy.set([74,65,77,49,1,1,104,2]);
  legacy[37]=1;
  for(let i=0;i<4;i++)
    legacy.set([32,72,64,28,0,1,3,100,104,88,72,55,78,i>>1,i%2],72+15*i);
  legacy.set([1,0,24,0,28,0,2,77,91,0],132);
  checksum(legacy);
  assert.equal(load(c,legacy),1);
  assert.deepEqual(snapshot(c),legacy);
  c.jam_drum_step(0,15,0);
  const upgraded=snapshot(c);
  assert.equal(upgraded[4],2);
  assert(Buffer.from(midiFile(legacy)).includes(Buffer.from([145,77,91])));
  assert.deepEqual(upgraded.slice(72,142),legacy.slice(72,142));
  assert.equal(load(c,upgraded),1);
  assert.equal(c.action(2,0),0);
  assert.equal(c.jam_pitch_step(1,1),77);
  assert.equal(c.jam_pitch_step(2,1),0);
});

test("invalid v2 editor settings with a valid checksum leave the open set intact",()=>{
  const c=browserEngine();
  c.jam_global_edit(1,0,7);
  c.jam_drum_step(0,15,0);
  const original=snapshot(c);
  const corruptScale=original.slice();
  corruptScale[76]=255;
  const corruptPins=original.slice();
  corruptPins[corruptPins.length-4-25+2]|=1;
  for(const invalid of [corruptScale,corruptPins]) {
    assert.equal(load(c,checksum(invalid)),0);
    assert.deepEqual(snapshot(c),original);
  }
});

test("custom scales transpose, survive a take and export the same MIDI after reopening",()=>{
  const c=browserEngine();
  assert.equal(load(c,reference),1);
  assert.equal(snapshot(c)[4],2);
  for(const [scale,count] of [7,7,7,7,7,7,7,5,5].entries()) {
    c.jam_global_edit(2,0,scale);
    assert.equal(c.jam_edit_mask().toString(2).replaceAll("0","").length,count);
  }
  c.jam_global_edit(2,0,9);
  c.jam_toggle_scale_note(3); // Add Eb to D Dorian.
  const mask=c.jam_edit_mask();
  assert.equal(mask,0x6af);
  c.jam_global_edit(2,0,7);
  c.jam_global_edit(1,0,5);
  c.jam_global_edit(2,0,9);
  assert.equal(c.jam_edit_mask(),mask);
  c.jam_generate(1);
  c.action(0,0);
  while(c.status(1)<5) c.render(256);
  assert.equal(c.action(1,0),0);
  c.action(0,0);
  const file=snapshot(c);
  assert.equal(file[4],3);
  const reopened=browserEngine();
  assert.equal(load(reopened,file),1);
  assert.equal(reopened.jam_edit_mask(),mask);
  assert.equal(reopened.jam_global_value(1,0),5);
  assert.deepEqual(snapshot(reopened),file);
  assert.deepEqual(midiFile(snapshot(reopened)),midiFile(file));
  for(const [lo,hi] of [[0,0],[1,16]]) {
    const bad=file.slice();
    bad.set([lo,hi],70);
    assert.equal(load(reopened,checksum(bad)),0);
    assert.deepEqual(snapshot(reopened),file);
  }
});

test("a Ryukyu take reopens with its preset and the separately edited custom scale",()=>{
  const c=browserEngine();
  c.jam_global_edit(2,0,9);
  c.jam_toggle_scale_note(3);
  const custom=c.jam_edit_mask();
  c.jam_global_edit(2,0,10);
  c.action(0,0);
  while(c.status(1)<5) c.render(256);
  assert.equal(c.action(1,0),0);
  c.action(0,0);
  const reopened=browserEngine();
  assert.equal(load(reopened,snapshot(c)),1);
  assert.equal(reopened.jam_global_value(2,0),10);
  assert.equal(reopened.jam_edit_mask(),0x8b1);
  reopened.jam_global_edit(2,0,9);
  assert.equal(reopened.jam_edit_mask(),custom);
});

test("fresh seeds change the live take",()=>{
  function capture(seed) {
    const c=browserEngine();
    c.jam_mix_seed(seed);
    c.jam_knob(2,127);
    c.action(0,0);
    while(c.status(1)<5) c.render(256);
    assert.equal(c.action(1,-1),0);
    return snapshot(c);
  }
  assert.notDeepEqual(capture(0),capture(12345));
});

test("browser captures a Keys edit over A's locked bass and reopens both sounds",()=>{
  const c=browserEngine();
  function reachBar(bar) {
    while(c.status(1)<bar) c.render(256);
  }
  c.action(0,0);
  reachBar(5);
  assert.equal(c.action(1,0),0);
  assert.equal(c.action(2,0),0);
  reachBar(6);
  assert.equal(c.action(3,1),0);
  assert.equal(c.action(2,-1),0);
  reachBar(7);
  c.jam_part_knob(0,4);
  c.jam_part_knob(18,2);
  c.jam_part_knob(1,100);
  c.jam_part_knob(2,3);
  c.jam_part_knob(3,81);
  assert.equal(c.status(15),81);
  // Start B at the next full phrase so the locked riff aligns with A.
  reachBar(15);
  assert.equal(c.action(1,1),0);
  c.action(0,0);
  c.action(4,1);
  const file=snapshot(c);
  const midi=Buffer.from(midiFile(file));
  assert(midi.includes(Buffer.from([193,81]))); // Synth chords
  assert(midi.includes(Buffer.from([194,4])));  // EP replies
  const view=new DataView(file.buffer,file.byteOffset,file.byteLength);
  function take(offset) {
    const bass=[], replies=[], sounds=[];
    for(let b=0;b<4;b++) {
      const bar=offset+b*15;
      sounds.push([file[bar+6],file[bar+12],file[bar+3]]);
    }
    const count=view.getUint16(offset+60,true);
    let pos=offset+62;
    for(let i=0;i<count;i++,pos+=8) {
      if(file[pos+4]===1) bass.push(file.slice(pos,pos+8));
      if(file[pos+4]===2 && file[pos+5]>=72) replies.push(file[pos+5]);
    }
    return {bass,replies,sounds,end:pos};
  }
  const a=take(72), b=take(a.end);
  assert(a.bass.length>0);
  assert.deepEqual(b.bass,a.bass);
  assert.deepEqual(a.sounds,Array(4).fill([2,78,28]));
  assert.deepEqual(b.sounds,Array(4).fill([5,100,81]));
  assert(b.replies.length>a.replies.length);
  assert.equal(load(c,file),1);
  assert.deepEqual(snapshot(c),file);
  assert.deepEqual([0,1,2].map(i=>c.jam_part_value(i)),[4,100,3]);
});

test("browser opens the device file, renders audio, and rejects a broken import atomically",()=>{
  const c=browserEngine();
  c.jam_mix_seed(98765);
  assert.equal(load(c,reference),1);
  assert.deepEqual(snapshot(c),reference);
  const broken=reference.slice();
  broken[40]^=1;
  assert.equal(load(c,broken),0);
  assert.deepEqual(snapshot(c),reference);
  assert.equal(c.action(5,0),0);
  const elapsed=Math.ceil(16*4*60*44100/104);
  const rendered=Buffer.alloc(elapsed*4);
  let squares=0,peak=0,offset=0;
  for(let i=0;i<=elapsed;i+=128) {
    c.render(128);
    for(const sample of new Int32Array(c.memory.buffer,c.audio_ptr(),256)) {
      if(offset<rendered.length) {
        rendered.writeInt16LE(Math.trunc(sample/256),offset);
        offset+=2;
      }
      squares+=(sample/8388608)**2;
      peak=Math.max(peak,Math.abs(sample));
    }
  }
  assert.equal(c.status(0),0);
  assert(squares/(elapsed*2)>0.0001 && peak<8388607);
  assert(rendered.equals(referenceAudio),"browser playback differs from the host WAV");
});

test("Mac SysEx client reads and writes a real firmware session",async t=>{
  const process=spawn(host,["--wire"]);
  t.after(()=>process.stdin.end());
  const input=new EventTarget();
  createInterface({input:process.stdout}).on("line",line=>{
    const event=new Event("midimessage");
    event.data=Uint8Array.from(Buffer.from(line,"hex"));
    input.dispatchEvent(event);
  });
  const output={send(frame) {process.stdin.write(Buffer.from(frame).toString("hex")+"\n");}};
  const port=new SetPort(input,output);
  await port.request(1);
  await port.send(reference);
  assert.deepEqual(await port.read(),reference);
  const corrupt=reference.slice(); corrupt[100]^=1;
  await assert.rejects(port.send(corrupt),/Invalid set/);
  assert.deepEqual(await port.read(),reference);
});

function parseMidi(file) {
  const bytes=Buffer.from(file),tracks=[];
  let at=14;
  while(at<bytes.length) {
    assert.equal(bytes.toString("ascii",at,at+4),"MTrk");
    const end=at+8+bytes.readUInt32BE(at+4);
    const track={events:[]};
    at+=8;
    let tick=0;
    while(at<end) {
      let delay=0,byte;
      do {byte=bytes[at++];delay=delay*128+(byte&127);} while(byte&128);
      tick+=delay;
      const status=bytes[at++];
      if(status===255) {
        const type=bytes[at++],len=bytes[at++];
        if(type===3) track.name=bytes.toString("ascii",at,at+len);
        if(type===81) track.tempo=bytes.readUIntBE(at,3);
        at+=len;
      } else {
        const size=(status>>4)===12?1:2;
        track.events.push({tick,status,data:[...bytes.subarray(at,at+size)]});
        at+=size;
      }
    }
    track.end=tick;
    tracks.push(track);
  }
  assert.equal(at,bytes.length);
  return tracks;
}

test("MIDI expands the order into three instrument tracks on a 96 PPQ clock",()=>{
  const bytes=Buffer.from(midiFile(reference));
  assert.equal(bytes.toString("ascii",0,4),"MThd");
  assert.equal(bytes.readUInt16BE(8),1);
  assert.equal(bytes.readUInt16BE(10),4);
  assert.equal(bytes.readUInt16BE(12),96);
  const tracks=parseMidi(bytes);
  assert.deepEqual(tracks.map(t=>t.name),["JAM-1","Drums","Bass","Keys"]);
  assert.equal(tracks[0].tempo,Math.round(60000000/104));
  assert(tracks.every(t=>t.end===6144));
  for(const [i,track] of tracks.slice(1).entries()) {
    const notes=track.events.filter(e=>(e.status>>4)===9);
    assert(notes.length>20);
    assert(notes.every(e=>(i===2?[1,2]:[[9],[0]][i]).includes(e.status&15)));
  }
});

test("v7 recalls a locked Lead with its own sound, notes and MIDI channel",()=>{
  const c=browserEngine();
  const phrasePage=3, mixPage=4;
  c.jam_lead_toggle();
  c.jam_knob(2,0);
  c.jam_part_knob(c.jam_page_control(mixPage,-1),3);
  c.jam_part_knob(c.jam_page_control(mixPage,0),82);
  c.jam_part_knob(c.jam_page_control(mixPage,3),51);
  c.action(0,0);
  while(c.status(1)<5) c.render(256);
  assert.equal(c.action(1,0),0);
  c.action(0,0);
  assert.equal(c.action(2,0),0);
  assert.equal(c.action(3,4),0);
  assert.equal(c.action(2,-1),0);
  c.jam_lead_toggle();
  c.jam_generate(0);
  c.jam_lead_generate(0);
  c.jam_part_knob(c.jam_page_control(phrasePage,-1),1);
  c.action(0,0);
  while(c.status(1)<5) c.render(256);
  assert.equal(c.action(1,1),0);
  c.action(0,0);
  c.action(4,0);
  c.action(4,1);
  const file=snapshot(c);
  assert.equal(file[4],7);
  const restored=browserEngine();
  assert.equal(load(restored,file),1);
  assert.deepEqual(snapshot(restored),file);
  assert.equal(restored.jam_lead_enabled(),0);
  const midi=midiFile(file);
  assert.equal(midi[11],5);
  const tracks=parseMidi(midi);
  const notes=tracks[4].events.filter(e=>e.status===0x93 || e.status===0x83);
  assert(notes.length>=16);
  const first=notes.filter(e=>e.tick<1536);
  assert.deepEqual(notes.filter(e=>e.tick>=1536).map(e=>({...e,tick:e.tick-1536})),first);
  assert(Buffer.from(midi).includes(Buffer.from("Lead")));
  assert(Buffer.from(midi).includes(Buffer.from([195,16])));
  assert(Buffer.from(midi).includes(Buffer.from([179,7,82])));
  assert(Buffer.from(midi).includes(Buffer.from([179,94,51])));
});

test("saved v6 and v4 Ryukyu phrases retain their sound until a whole reroll",()=>{
  const c=browserEngine();
  c.jam_global_edit(1,0,0);
  c.jam_global_edit(2,0,10);
  c.jam_lead_toggle();
  const v6=snapshot(c);
  v6[4]=6;
  assert.equal(load(c,checksum(v6)),1);
  const contour=()=>Array.from(new Uint8Array(c.memory.buffer,c.jam_lead_view(),64));
  const first=contour();
  assert.deepEqual([0,6,10,32,38,44,48,50].map(i=>first[i]),[64,65,67,64,65,67,71,72]);
  c.jam_global_edit(5,2,4); // Keep the G slot's root-only voicing, now on E.
  const borrowed=contour();
  assert.deepEqual(borrowed.slice(0,42),first.slice(0,42));
  assert.equal(borrowed[42],64);
  assert.deepEqual(borrowed.slice(44),first.slice(44));
  c.jam_global_edit(5,2,7);
  const legacy=snapshot(c);
  c.jam_lead_generate(1);
  assert.equal(snapshot(c)[4],6);
  assert.deepEqual(contour().slice(0,32),first.slice(0,32));
  c.jam_generate(0);
  assert.equal(snapshot(c)[4],7);
  legacy[4]=4;
  assert.equal(load(c,checksum(legacy)),1);
  const old=contour();
  assert.deepEqual([0,2,6,40,44,46].map(i=>old[i]),[64,65,67,64,65,67]);
  c.jam_lead_generate(1);
  assert.equal(snapshot(c)[4],4);
  assert.deepEqual(contour().slice(0,32),old.slice(0,32));
  c.jam_lead_generate(0);
  const next=snapshot(c),riff=contour();
  assert.equal(next[4],7);
  assert.equal(load(c,next),1);
  assert.deepEqual(contour(),riff);
});

test("a saved v5 riff retains its timing through mix edits and ending edits",()=>{
  const c=browserEngine();
  c.jam_lead_toggle();
  c.jam_lead_generate(0);
  c.jam_lead_generate(1);
  const v5=snapshot(c);
  v5[4]=5;
  assert.equal(load(c,checksum(v5)),1);
  const contour=()=>Array.from(new Uint8Array(c.memory.buffer,c.jam_lead_view(),64));
  const original=contour();
  const edges=original.flatMap((n,i)=>n && n!==original[i-1]?[[i,n]]:[]);
  assert.deepEqual(edges,[[0,69],[6,69],[34,69],[40,69],[42,71],[48,71],[52,72],[54,74]]);
  c.jam_part_knob(c.jam_page_control(4,0),87);
  c.jam_lead_generate(1);
  assert.deepEqual(contour().slice(0,32),original.slice(0,32));
  assert.equal(snapshot(c)[4],5);
  c.jam_lead_generate(0);
  assert.equal(snapshot(c)[4],7);
});

test("live Lead develops over four passes, holds its current ending and restarts a new riff",()=>{
  const c=browserEngine();
  c.jam_lead_toggle();
  c.jam_global_edit(1,0,0);
  c.jam_global_edit(2,0,10);
  const contour=()=>new Uint8Array(c.memory.buffer,c.jam_lead_view(),64).slice();
  const opening=contour();
  function atBar(bar) {
    while(c.status(1)<bar) c.render(256);
    return contour();
  }
  c.action(0,0);
  assert.deepEqual(atBar(1),opening);
  const sustained=atBar(5);
  assert.notDeepEqual(sustained,opening);
  c.jam_knob(2,0);
  assert.deepEqual(atBar(9),sustained);
  c.jam_knob(2,64);
  const pickup=atBar(13), peak=atBar(17);
  assert.equal(pickup[46],pickup[48]);
  assert(pickup[46]>0);
  assert.equal(peak.filter(Boolean).at(-1),72);
  assert.deepEqual(atBar(21),opening);
  assert.deepEqual(atBar(25),sustained);
  for (const p of [sustained,pickup,peak]) assert.deepEqual(p.slice(0,32),opening.slice(0,32));
  c.jam_lead_generate(0);
  const fresh=atBar(29);
  c.action(0,0);
  assert.deepEqual(fresh,contour());
  c.jam_knob(2,32);
  c.action(0,0);
  assert.deepEqual(atBar(1),fresh);
  assert.deepEqual(atBar(5),fresh);
  assert.notDeepEqual(atBar(9),fresh);
});

test("Groove rerolls respect the selected take, queued source and locks",()=>{
  const c=browserEngine();
  assert.equal(c.action(6,0),0);
  assert.equal(c.jam_lead_enabled(),1);
  c.action(0,0);
  while(c.status(1)<5) c.render(256);
  assert.equal(c.action(1,0),0);
  c.action(2,0);
  assert.equal(c.action(6,1),0);
  assert.equal(c.status(4),0);
  while(c.status(1)<6) c.render(256);
  assert.equal(c.status(3),0);
  c.action(3,4);
  const captured=snapshot(c);
  assert.equal(c.action(6,0),7);
  assert.deepEqual(snapshot(c),captured);
  for(const part of [0,1,2]) c.action(3,part);
  assert.equal(c.action(6,1),7);
  assert.deepEqual(snapshot(c),captured);
  c.action(3,0);
  assert.equal(c.action(6,1),0);
  assert.equal(c.status(3),0);
  const edited=snapshot(c);
  const endOfTake=134+8*new DataView(captured.buffer).getUint16(132,true);
  assert.deepEqual(edited.slice(0,endOfTake),captured.slice(0,endOfTake));
  assert.notDeepEqual(edited,captured);
});

test("new melodic voices survive capture and use distinct MIDI programs",()=>{
  const c=browserEngine();
  for(const [page,choice] of [[0,5],[5,6],[3,7],[8,3],[11,4]])
    c.jam_part_knob(c.jam_page_control(page,-1),choice);
  c.jam_lead_toggle();
  c.action(0,0);
  while(c.status(1)<5) c.render(256);
  assert.equal(c.action(1,0),0);
  c.action(0,0);
  c.action(4,0);
  const file=snapshot(c);
  assert.equal(load(c,file),1);
  assert.deepEqual(snapshot(c),file);
  const midi=Buffer.from(midiFile(file));
  for(const [channel,program] of [[0,39],[1,10],[2,71],[3,12]])
    assert(midi.includes(Buffer.from([192+channel,program])));
});

test("repeat settings round-trip without changing a legacy lead recipe",()=>{
  const c=browserEngine(), repeat=c.jam_page_control(17,0);
  c.jam_lead_toggle();
  const legacy=snapshot(c);
  legacy[4]=5;
  assert.equal(load(c,checksum(legacy)),1);
  assert.equal(c.jam_part_value(repeat),1);
  c.jam_part_knob(repeat,2);
  const file=snapshot(c), reopened=browserEngine();
  assert.equal(file[4],8);
  assert.equal(load(reopened,file),1);
  assert.equal(reopened.jam_part_value(repeat),2);
  const corrupt=file.slice();
  corrupt[corrupt.length-7]=3;
  assert.equal(load(reopened,checksum(corrupt)),0);
  reopened.jam_part_knob(repeat,1);
  assert.deepEqual(snapshot(reopened),legacy);
});

test("progression rolls offer distinct cadences and preserve written and held bars",()=>{
  const c=browserEngine(), roots=()=>Array.from({length:4},(_,i)=>c.jam_chord_info(i)&15);
  c.jam_global_edit(1,0,0);
  c.jam_global_edit(2,0,0);
  for(let i=0;i<4;i++) c.jam_global_edit(4,i,0);
  const patterns=new Set();
  for(let i=0;i<24;i++) {
    c.jam_generate(1);
    patterns.add(roots().join(","));
  }
  assert(patterns.size>=12);
  assert(patterns.has("0,7,9,5") && patterns.has("2,7,0,0"));
  c.jam_global_edit(2,0,10); // Ryukyu
  c.jam_global_edit(5,1,3);
  c.jam_global_edit(4,2,2);
  const written=c.jam_chord_info(1);
  for(let i=0;i<24;i++) {
    c.jam_generate(1);
    assert.equal(c.jam_chord_info(1),written);
    assert.equal(c.jam_chord_info(2),written);
    for(const slot of [0,3]) assert(c.jam_edit_mask() & (1<<roots()[slot]));
  }
  const reopened=browserEngine();
  assert.equal(load(reopened,snapshot(c)),1);
  c.jam_generate(1);
  reopened.jam_generate(1);
  assert.deepEqual(snapshot(c),snapshot(reopened));
});

test("mix faders scale MIDI channel volumes while preserving captured notes and sounds",()=>{
  const c=browserEngine(), faders=[0,32,64,96,110];
  c.jam_lead_toggle();
  c.action(0,0);
  while(c.status(1)<5) c.render(256);
  c.action(1,0);
  c.action(0,0);
  c.action(4,0);
  const dry=snapshot(c), original=parseMidi(midiFile(dry));
  const knobs=[0,1,2,3,-1].map(knob=>c.jam_page_control(18,knob));
  knobs.forEach((control,i)=>c.jam_part_knob(control,faders[i]));
  const mixed=snapshot(c), reopened=browserEngine();
  assert.equal(load(reopened,mixed),1);
  assert.deepEqual(knobs.map(k=>reopened.jam_part_value(k)),faders);
  const tracks=parseMidi(midiFile(snapshot(reopened)));
  const channels=[9,0,1,3,2];
  for(const [i,track] of original.entries()) {
    assert.deepEqual(tracks[i].events,track.events.map(event=>{
      if((event.status>>4)!==11 || event.data[0]!==7) return event;
      const fader=faders[channels.indexOf(event.status & 15)];
      return {...event,data:[7,Math.round(event.data[1]*fader/127)]};
    }));
  }
  for(const k of knobs) reopened.jam_part_knob(k,127);
  assert.deepEqual(snapshot(reopened),dry);
});

test("a fully muted set starts silently from Live, a take or the order",()=>{
  for(const mode of [-1,0,2]) {
    const c=browserEngine();
    assert.equal(load(c,reference),1);
    for(const knob of [-1,0,1,2,3]) c.jam_part_knob(c.jam_page_control(18,knob),0);
    if(mode===0) c.action(2,0);
    assert.equal(c.action(mode===2?5:0,0),0);
    for(let i=0;i<168;i++) {
      c.render(256);
      assert(new Int32Array(c.memory.buffer,c.audio_ptr(),512).every(sample=>sample===0));
    }
  }
});

function reachBar(c, bar, tick=0) {
  while (c.status(1)<bar || (c.status(1)===bar && c.status(2)<tick)) c.render(128);
}
function learnPair(c,spacing=250) {
  c.jam_global_edit(0,0,120);
  c.jam_learn_begin();
  for (const [note,time] of [[62,1000],[65,1000+spacing]]) {
    c.jam_learn_key(note,1,time);
    c.jam_learn_key(note,0,time+125);
  }
  assert.equal(c.jam_learn_count(),2);
  assert.equal(c.jam_learn_finish(),0);
  assert.equal(c.jam_learn_count(),-1);
}
function finishTake(c, slot=0) {
  reachBar(c,5);
  assert.equal(c.action(1,slot),0);
  c.action(0,0);
  c.action(4,slot);
  return snapshot(c);
}

function chordAt(keys,tick) {
  return keys.events.filter(e=>e.status===0x91 && e.tick===tick).map(e=>e.data[0]).sort((a,b)=>a-b);
}

test("standalone Pings keep the full accompaniment with Lead off or locked to silence",()=>{
  const c=browserEngine();
  c.jam_part_knob(c.jam_page_control(5,0),3);
  c.action(0,0);
  finishTake(c);
  c.action(2,0);
  assert.equal(c.action(3,4),0);
  c.action(2,-1);
  c.jam_lead_toggle();
  c.action(0,0);
  const [,,,keys]=parseMidi(midiFile(finishTake(c,1)));
  for (const start of [0,1536]) {
    assert(keys.events.some(e=>e.status===0x92 && e.tick===start+27));
    assert.deepEqual(chordAt(keys,start+48),[60,64,65,69]);
  }
});

test("chords leave space for sustained Lead and Pings, then open up in the rests",()=>{
  const c=browserEngine();
  c.jam_knob(2,0);
  c.jam_lead_toggle();
  c.jam_part_knob(c.jam_page_control(5,0),3); // Answer Most
  c.jam_part_knob(c.jam_page_control(7,3),1); // Copy
  c.action(0,0);
  const file=finishTake(c);
  const [,,,keys]=parseMidi(midiFile(file));
  assert.deepEqual(chordAt(keys,48),[53,60]); // F3 and C4 under E4
  assert.deepEqual(chordAt(keys,144),[53,60]);
  assert.deepEqual(chordAt(keys,384+144),[53,60]); // F4 reply is still sounding
  assert.deepEqual(chordAt(keys,768+48),[53,59]); // Keep F3, move C4 to B3
  assert.deepEqual(chordAt(keys,1152+48),[62,64,65,71]);

  assert.equal(load(c,file),1);
  c.action(2,0);
  assert.equal(c.action(3,4),0);
  c.action(2,-1);
  c.jam_lead_toggle();
  c.action(0,0);
  const [,,,locked]=parseMidi(midiFile(finishTake(c,1)));
  assert.deepEqual(chordAt(locked,1536+48),[53,60]);
  assert.deepEqual(chordAt(locked,1536+1152+48),[62,64,65,71]);
});

test("an upcoming learned note only thins a chord whose gate reaches it",()=>{
  for (const gate of [64,1]) {
    const c=browserEngine();
    learnPair(c,375);
    c.jam_part_knob(c.jam_page_control(0,2),gate);
    c.action(0,0);
    const [,,,keys]=parseMidi(midiFile(finishTake(c)));
    assert.deepEqual(chordAt(keys,48),gate===64 ? [53,60] : [60,64,65,69]);
    assert.deepEqual(chordAt(keys,144),[60,64,65,69]);
  }
});

test("three band feels place bass and snare differently over the same locked Lead",()=>{
  const source=browserEngine();
  learnPair(source);
  source.action(0,0);
  const original=finishTake(source);
  const bass=[],snare=[],comp=[];
  for (const feel of [1,2,3]) {
    const c=browserEngine();
    assert.equal(load(c,original),1);
    c.action(2,0);
    assert.equal(c.action(3,4),0);
    c.action(2,-1);
    c.jam_part_knob(c.jam_page_control(19,-1),feel);
    c.action(0,0);
    const file=finishTake(c,1);
    const [,drums,low,keys,lead]=parseMidi(midiFile(file));
    const attacks=(track,status)=>track.events.filter(e=>e.status===status && e.tick>=1536 && e.tick<1920);
    bass.push(attacks(low,144).map(e=>e.tick-1536));
    snare.push(attacks(drums,153).filter(e=>e.data[0]===38).map(e=>e.tick-1536));
    comp.push([...new Set(attacks(keys,145).map(e=>e.tick-1536))]);
    const notes=lead.events.filter(e=>(e.status&15)===3 && (e.status>>4===9 || e.status>>4===8));
    assert.deepEqual(notes.filter(e=>e.tick>=1536).map(e=>({...e,tick:e.tick-1536})),notes.filter(e=>e.tick<1536));
    assert.equal(load(c,file),1);
    assert.equal(c.jam_part_value(c.jam_page_control(19,-1)),feel);
    assert.deepEqual(snapshot(c),file);
  }
  assert.deepEqual(snare,[[192],[96,288],[96,288]]);
  assert.deepEqual(bass[2],[48,144,240,336]);
  assert.equal(new Set(bass.map(String)).size,3);
  assert.equal(new Set(comp.map(String)).size,3);
});

test("learned attacks and rests survive new endings, with two-note replies in the gaps",()=>{
  for (const mode of [1,2]) {
    const c=browserEngine();
    learnPair(c);
    c.jam_lead_generate(1);
    c.jam_part_knob(c.jam_page_control(5,0),3); // Answer Most
    c.jam_part_knob(c.jam_page_control(7,3),mode);
    c.action(0,0);
    const file=finishTake(c);
    assert.equal(file[4],9);
    assert.equal(load(c,file),1);
    assert.deepEqual(snapshot(c),file);
    const [,,,keys,lead]=parseMidi(midiFile(file));
    const notes=lead.events.filter(e=>e.status===147 && e.tick<768);
    assert.deepEqual(notes.map(e=>[e.tick,e.data[0]]),[[0,62],[48,65]]);
    assert.deepEqual(lead.events.filter(e=>e.status===131 && e.tick<768).map(e=>e.tick),[24,72]);
    const pings=keys.events.filter(e=>e.status===146 && e.tick<768);
    assert.deepEqual(pings.map(e=>e.data[0]),mode===1?[62,65]:[65,62]);
    assert.equal(pings[1].tick-pings[0].tick,48);
    assert(pings[0].tick>=72);
    const invalid=file.slice();
    const motif=invalid.length-6-invalid.at(-5)-16-4-13;
    invalid[motif]=5;
    assert.equal(load(c,checksum(invalid)),0);
    assert.deepEqual(snapshot(c),file);
  }
});

test("Break and Fill last one live bar, and captured beat-three harmony follows the take",()=>{
  const c=browserEngine();
  learnPair(c);
  c.jam_part_knob(c.jam_page_control(17,0),0); // Two-bar statements.
  c.jam_global_edit(5,3,4); // E minor
  c.jam_global_edit(6,3,1);
  c.jam_global_edit(5,4,9); // A7 at bar 4, beat 3
  c.jam_global_edit(6,4,0);
  c.jam_global_edit(7,4,1);
  const turn=c.jam_chord_info(4), before=c.jam_chord_info(3);
  assert.notEqual(turn,before);
  assert.notEqual(c.action(7,1),0);
  c.action(0,0);
  reachBar(c,1,96);
  c.action(7,2);
  assert.equal(c.action(7,1),0); // Latest cue wins.
  reachBar(c,2,96);
  assert.equal(c.action(7,2),0);
  reachBar(c,4,160);
  assert.equal(c.jam_chord_info(-1),before);
  reachBar(c,4,192);
  assert.equal(c.jam_chord_info(-1),turn);
  const file=finishTake(c);
  const [,drums,bass,keys,lead]=parseMidi(midiFile(file));
  assert(lead.events.some(e=>e.status===147 && e.tick>=384 && e.tick<768));
  for (const track of [drums,bass,keys])
    assert.equal(track.events.filter(e=>e.status>>4===9 && e.tick>=384 && e.tick<768).length,0);
  const snare=drums.events.filter(e=>e.status===153 && e.data[0]===38);
  assert.deepEqual(snare.filter(e=>e.tick>=1056 && e.tick<1152).map(e=>e.tick),[1056,1083,1104]);
  assert(drums.events.some(e=>e.status===153 && e.tick===1152));
  assert(bass.events.some(e=>e.status===144 && e.tick>=1344 && e.data[0]%12===9));
  assert.equal(load(c,file),1);
  c.jam_global_edit(4,4,0);
  assert.equal(c.action(2,0),0);
  c.action(0,0);
  reachBar(c,4,192);
  assert.equal(c.jam_chord_info(-1),turn);
  assert.notEqual(c.action(7,2),0);
});
