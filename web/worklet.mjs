class JamProcessor extends AudioWorkletProcessor {
  constructor({processorOptions}) {
    super();
    this.core=new WebAssembly.Instance(processorOptions.module).exports;
    this.core.jam_init();
    this.core.jam_mix_seed(processorOptions.seed);
    this.frames=0;
    this.port.onmessage=({data:{id,cmd,arg,value,file}})=>{
      const c=this.core;
      let result=0, bytes, capture;
      if(cmd==="action") result=c.action(arg,value);
      if(cmd==="capture") {
        const slot=arg<0 ? (c.status(7)&1) : arg;
        result=c.action(1,arg);
        capture={slot,bar:c.status(1)};
      }
      if(cmd==="knob") c.jam_knob(arg,value);
      if(cmd==="partKnob") c.jam_part_knob(arg,value);
      if(cmd==="save") {
        const n=c.snapshot();
        bytes=new Uint8Array(c.memory.buffer,c.file_ptr(),n).slice();
      }
      if(cmd==="saved") c.saved();
      if(cmd==="open") {
        if(file.length>9000 || c.status(0)) result=c.status(0)?5:6;
        else {
          new Uint8Array(c.memory.buffer,c.file_ptr(),file.length).set(file);
          if(!c.restore(file.length)) result=6;
        }
      }
      if(cmd==="name") {
        if(!/^[ -~]{1,24}$/.test(value)) result=6;
        else {
          const target=new Uint8Array(c.memory.buffer,c.file_ptr(),24);
          for(let i=0;i<value.length;i++) target[i]=value.charCodeAt(i);
          if(!c.rename_set(value.length)) result=6;
        }
      }
      this.report();
      this.port.postMessage({id,result,bytes,capture});
    };
    this.report();
  }
  report() {
    const c=this.core;
    const state=Array.from({length:16+c.status(9)},(_,i)=>c.status(i));
    const name=new Uint8Array(c.memory.buffer,c.set_name(),25);
    const parts=Array.from({length:10},(_,i)=>c.jam_part_value(i));
    this.port.postMessage({state,parts,name:String.fromCharCode(...name.slice(0,name.indexOf(0)))});
  }
  process(_,outputs) {
    const c=this.core,[left,right]=outputs[0];
    for(let off=0;off<left.length;off+=256) {
      const n=Math.min(256,left.length-off);
      c.render(n);
      const src=new Int32Array(c.memory.buffer,c.audio_ptr(),2*n);
      for(let i=0;i<n;i++) {
        left[off+i]=src[2*i]/8388608;
        right[off+i]=src[2*i+1]/8388608;
      }
    }
    this.frames+=left.length;
    if(this.frames>=4410) {this.frames=0;this.report();}
    return true;
  }
}
registerProcessor("jam-1",JamProcessor);
