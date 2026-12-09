// The caller validates the entire JAM1 file with the firmware decoder before export.
const text = new TextEncoder();
const uint32 = n => [n >>> 24, n >>> 16 & 255, n >>> 8 & 255, n & 255];
function vlq(n) {
  const bytes = [n & 127];
  while ((n >>>= 7)) bytes.unshift(128 | (n & 127));
  return bytes;
}
function track(name, events, end) {
  const label = [...text.encode(name)];
  const data = [0,255,3,label.length,...label];
  let last = 0;
  events.sort((a,b) => a.tick - b.tick || a.priority - b.priority);
  for (const e of events) {
    data.push(...vlq(e.tick-last), ...e.bytes);
    last = e.tick;
  }
  data.push(...vlq(end-last),255,47,0);
  return [...text.encode("MTrk"), ...uint32(data.length), ...data];
}
export function midiFile(file) {
  const view = new DataView(file.buffer, file.byteOffset, file.byteLength);
  const extended = file[4] >= 8;
  const version = extended ? file.at(-6) : file[4];
  const controls = file.length - 4 - (extended ? file.at(-5)+2 : 0);
  const takeCount = (file[5]&1)+(file[5]>>1);
  const recipeEnd = controls - (file[4]===9 ? 13+4+16*takeCount : 0);
  // Extended controls store Repeat first, then the five mixer channels.
  const faders = extended ? file.subarray(controls+1,file.length-6) : [];
  const level = (channel,captured)=>Math.round(captured*(faders[channel] ?? 127)/127);
  const takes = [];
  let pos = 72;
  for (let slot=0; slot<2; slot++) {
    if (!(file[5] & (1<<slot))) continue;
    const bars = file.slice(pos,pos+60);
    pos += 60;
    const count = view.getUint16(pos,true);
    pos += 2;
    const events = [];
    for (let i=0; i<count; i++,pos+=8) {
      events.push({tick:view.getUint16(pos,true), duration:view.getUint16(pos+2,true),
        part:file[pos+4], note:file[pos+5], velocity:file[pos+6],ping:file[pos+7]===1});
    }
    takes[slot] = {bars, events};
  }
  // In v2 the per-bar sound snapshots follow the editor recipe and end at the checksum.
  if (version>=2) {
    const barBytes=version>=4?26:22;
    const present=takes.filter(Boolean);
    let at=recipeEnd-present.length*4*barBytes;
    for(const take of present) {
      take.pings=[];
      take.lead=[];
      for(let bar=0;bar<4;bar++,at+=barBytes) {
        if(version>=4) take.lead.push(file.slice(at+22,at+26));
        take.pings.push({patch:file[at+3],level:file[at+5],echo:file[at+6]});
      }
    }
  }
  const order = file.slice(38,38+file[37]);
  if (!order.length) throw Error("Append a take to the playback order first.");
  const bpm = file[6], tempo = Math.round(60000000/bpm);
  const parts = [[],[],[]], channels = [9,0,1], programs = [0,33,7,4,16,81,34,38,10,71,12,39];
  if(version>=4) parts.push([]);
  const currentProgram = [null, null, null];
  const header = [{tick:0,priority:0,bytes:[255,81,3,...uint32(tempo).slice(1)]},
                  {tick:0,priority:1,bytes:[255,88,4,4,2,24,8]}];
  for (const [i,slot] of order.entries()) {
    const start = i*1536, take = takes[slot];
    header.push({tick:start,priority:2,bytes:[255,6,1,65+slot]});
    for (let b=0; b<4; b++) {
      for (let p=0; p<3; p++) {
        const tick=start+b*384, ch=channels[p];
        const program=programs[take.bars[b*15+4+p]];
        if (p && program !== currentProgram[p]) {
          parts[p].push({tick,priority:1,bytes:[192+ch,program]});
          currentProgram[p]=program;
        }
        parts[p].push({tick,priority:1,bytes:[176+ch,7,level(p,take.bars[b*15+7+p])]});
      }
      const tick=start+b*384;
      parts[2].push({tick,priority:1,bytes:[177,94,take.bars[b*15+3]]});
      if(take.lead?.length) {
        const [patch,volume,bright,echo]=take.lead[b];
        parts[3].push({tick,priority:1,bytes:[195,programs[patch]]},
          ...[[7,level(3,volume)],[74,bright],[94,echo]].map(([cc,v])=>({tick,priority:1,bytes:[179,cc,v]})));
      }
      if(take.pings) {
        const ping=take.pings[b];
        parts[2].push({tick,priority:1,bytes:[194,programs[ping.patch]]},
          {tick,priority:1,bytes:[178,7,level(4,ping.level)]}, {tick,priority:1,bytes:[178,94,ping.echo]});
      }
    }
    for (const e of take.events) {
      const tick=start+e.tick;
      if (e.part===3) {
        if (e.note===3) parts[2].push({tick,priority:2,bytes:[177,94,e.velocity]});
        continue;
      }
      const part=e.part===4?3:e.part;
      const ch=e.part===4?3:e.ping?2:channels[part];
      parts[part].push({tick,priority:3,bytes:[144+ch,e.note,e.velocity]},
        {tick:tick+e.duration,priority:0,bytes:[128+ch,e.note,0]});
    }
  }
  const end = order.length*1536;
  const chunks = [track("JAM-1",header,end),
    ...parts.map((events,p)=>track(["Drums","Bass","Keys","Lead"][p],events,end))];
  return Uint8Array.from([...text.encode("MThd"),0,0,0,6,0,1,0,chunks.length,0,96,...chunks.flat()]);
}
