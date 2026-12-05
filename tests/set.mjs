import test from "node:test";
import assert from "node:assert/strict";
import {readFile, mkdtemp, rm} from "node:fs/promises";
import {tmpdir} from "node:os";
import {join} from "node:path";
import {execFileSync} from "node:child_process";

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
