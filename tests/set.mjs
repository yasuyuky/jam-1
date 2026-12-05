import test from "node:test";
import assert from "node:assert/strict";
import {readFile, mkdtemp, rm} from "node:fs/promises";
import {tmpdir} from "node:os";
import {join} from "node:path";
import {spawn, execFileSync} from "node:child_process";
import {createInterface} from "node:readline";
import {SetPort} from "../web/usb.mjs";
import {midiFile} from "../web/midi.mjs";

const host = new URL("../build/jam-host",import.meta.url).pathname;
const temp = await mkdtemp(join(tmpdir(),"jam-set-"));
execFileSync(host,["--demo",temp]);
const reference = new Uint8Array(await readFile(join(temp,"evening-jam.jam1")));
const referenceAudio = (await readFile(join(temp,"evening-jam.wav"))).subarray(44);
await rm(temp,{recursive:true});
const module = await WebAssembly.compile(await readFile(new URL("../build/web/jam.wasm",import.meta.url)));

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

test("MIDI expands the order into three instrument tracks on a 96 PPQ clock",()=>{
  const bytes=Buffer.from(midiFile(reference));
  assert.equal(bytes.toString("ascii",0,4),"MThd");
  assert.equal(bytes.readUInt16BE(8),1);
  assert.equal(bytes.readUInt16BE(10),4);
  assert.equal(bytes.readUInt16BE(12),96);
  let at=14;
  const names=[],counts=[];
  for(let i=0;i<4;i++) {
    assert.equal(bytes.toString("ascii",at,at+4),"MTrk");
    const end=at+8+bytes.readUInt32BE(at+4);
    at+=8; let tick=0,notes=0;
    while(at<end) {
      let delay=0,byte;
      do {byte=bytes[at++];delay=delay*128+(byte&127);} while(byte&128);
      tick+=delay;
      const status=bytes[at++];
      if(status===255) {
        const type=bytes[at++],len=bytes[at++];
        if(type===3) names.push(bytes.toString("ascii",at,at+len));
        if(type===81) assert.equal(bytes.readUIntBE(at,3),Math.round(60000000/104));
        at+=len;
      } else {
        if(status>>4===9) {assert.equal(status&15,[9,0,1][i-1]);notes++;}
        at+=(status>>4)===12?1:2;
      }
    }
    assert.equal(tick,6144);
    counts.push(notes);
  }
  assert.equal(at,bytes.length);
  assert.deepEqual(names,["JAM-1","Drums","Bass","Keys"]);
  assert(counts.slice(1).every(n=>n>20));
});
