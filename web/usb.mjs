const PREFIX = [0xf0,0x7d,74,49,1];
const CHUNK=96;
const errors=["OK","Not ready","Full","Capacity exceeded","Empty","Stop the FM-1 first","Invalid set or transfer"];

export class SetPort {
  constructor(input, output) {
    this.input=input;
    this.output=output;
    this.id=1+Math.floor(Math.random()*126);
  }
  async request(cmd, offset=0, data=[]) {
    const base=[...PREFIX,cmd,this.id,offset & 127,offset >> 7];
    const frame=[...base,...data.flatMap(byte=>[byte>>4,byte&15]),247];
    for (let attempt=0; attempt<3; attempt++) {
      const answer=await new Promise((resolve,reject)=>{
        const clean=()=>{
          clearTimeout(timer);
          this.input.removeEventListener("midimessage",receive);
        };
        const receive=({data:r})=>{
          if (r.length<11 || r[r.length-1]!==247 || !PREFIX.every((x,i)=>r[i]===x) ||
              r[5] !== (cmd|64) || r[6]!==this.id || r[7]!==base[7] || r[8]!==base[8]) return;
          clean();
          if (r[9]) reject(Error(errors[r[9]] || "Device refused transfer"));
          else resolve(r.slice(10,-1));
        };
        const timer=setTimeout(()=>{clean();resolve(null);},1500);
        this.input.addEventListener("midimessage",receive);
        try { this.output.send(frame); } catch(error) { clean();reject(error); }
      });
      if (answer) return answer;
    }
    throw Error("No reply from JAM-1. Check the USB cable and firmware.");
  }
  session() { this.id = this.id%127+1; }
  async read() {
    this.session();
    const bytes=await this.request(2);
    if (bytes.length!==2) throw Error("Invalid set length.");
    const size=bytes[0]+128*bytes[1];
    if (size<76 || size>9000) throw Error("Invalid set length.");
    const file=new Uint8Array(size);
    for (let offset=0; offset<size; offset+=CHUNK) {
      const packed=await this.request(3,offset);
      const len=Math.min(CHUNK,size-offset);
      if (packed.length!==len*2 || packed.some(x=>x>15)) throw Error("Incomplete set chunk.");
      for (let i=0;i<len;i++) file[offset+i]=packed[i*2]*16+packed[i*2+1];
    }
    return file;
  }
  async send(file) {
    this.session();
    await this.request(4,file.length);
    for(let offset=0; offset<file.length; offset+=CHUNK)
      await this.request(5,offset,[...file.slice(offset,offset+CHUNK)]);
    await this.request(6,file.length);
  }
}
export async function connect() {
  if(!navigator.requestMIDIAccess) throw Error("Open this page in Chrome or Edge to use USB MIDI.");
  const midi=await navigator.requestMIDIAccess({sysex:true});
  const ports = map => [...map.values()].filter(p=>p.state==="connected" && /jam-1|fm-1/i.test(p.name));
  for(const output of ports(midi.outputs)) for(const input of ports(midi.inputs)) {
    const port=new SetPort(input,output);
    try { await port.request(1); return port; } catch { /* Try the next port pair. */ }
  }
  throw Error("No JAM-1 found. Connect the FM-1 with a USB data cable.");
}
