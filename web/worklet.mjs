import {performanceView} from "./harmony.mjs";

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
      if(cmd==="global") c.jam_global_edit(arg[0],arg[1],value);
      if(cmd==="scaleNote") c.jam_toggle_scale_note(arg);
      if(cmd==="leadGenerate") c.jam_lead_generate(arg);
      if(cmd==="leadToggle") c.jam_lead_toggle();
      if(cmd==="learnBegin") c.jam_learn_begin();
      if(cmd==="learnCancel") c.jam_learn_cancel();
      if(cmd==="learnKey") c.jam_learn_key(arg[0],arg[1],value);
      if(cmd==="learnFinish") result=c.jam_learn_finish();
      if(cmd==="generate") c.jam_generate(arg);
      if(cmd==="knob") c.jam_knob(arg,value);
      if(cmd==="drumStep") c.jam_drum_step(arg[0],arg[1],Number(value));
      if(cmd==="drumGenerate") c.jam_drum_generate(arg);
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
    const parts=[];
    for(let i=0;c.jam_part_value(i)>=0;i++) parts.push(c.jam_part_value(i));
    const visual=performanceView(c);
    const harmony={
      mask:c.jam_edit_mask(),
      slots:Array.from({length:4},(_,slot)=>Array.from({length:8},(_,i)=>c.jam_global_value(i,slot))),
      chords:Array.from({length:4},(_,i)=>c.jam_chord_info(i)),
      played:Array.from({length:4},(_,i)=>c.jam_played_chord(i)),
      pending:c.jam_harmony_pending(),sounding:c.jam_chord_info(-1),key:c.jam_sounding_key(),playhead:c.jam_phrase_slot()
    };
    this.port.postMessage({state,parts,harmony,visual,name:String.fromCharCode(...name.slice(0,name.indexOf(0)))});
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
