// SPDX-License-Identifier: GPL-3.0-only
function stringAt(e,p){
  let s='',b=new Uint8Array(e.memory.buffer);
  while(p&&b[p]&&s.length<70)s+=String.fromCharCode(b[p++]);
  return s;
}
function snapshot(e){
  const page=e.field(6),part=e.field(0),len=e.field(9,part)
  return {
    lcd:new Uint16Array(e.memory.buffer,e.draw(),57600).slice(),
    fields:Array.from({length:15},(_,i)=>e.field(i,part)),
    knobs:page===1?[0,1,2,3].map(k=>stringAt(e,e.knobName(k))):null,
    parts:[0,1,2,3].map(p=>[e.field(1,p),e.field(2,p),e.field(15,p)]),
    name:stringAt(e,e.workName()),root:e.root(),
    pattern:Array.from({length:len},(_,i)=>e.cell(part,i))
  }
}
if(typeof registerProcessor==='function')registerProcessor('m4',class extends AudioWorkletProcessor{
  constructor({processorOptions:{module,saved}}){
    super()
    const e=this.e=new WebAssembly.Instance(module).exports
    if(saved)new Uint8Array(e.memory.buffer,e.flash(),saved.length).set(saved)
    e.boot(!!saved)
    this.count=0;this.rev=e.revision();this.frames=e.frames()
    this.samples=new Int32Array(e.memory.buffer)
    this.port.onmessage=({data:[op,...args]})=>{
      if(op==='copy'||op==='download'){
        this.port.postMessage({[op==="copy"?"copy":"bin"]:new Uint8Array(e.memory.buffer,e.exportSet(),3840).slice()})
      }else if(op==='upload'){
        new Uint8Array(e.memory.buffer,e.project(),3840).set(args[0])
        this.port.postMessage({notice:e.importSet()?'Opened set.':'Invalid set. Nothing changed.'})
      }else e[op](...args)
      if(op==='key')e.poll()
      if(op==='part')this.port.postMessage(snapshot(e))
    }
  }
  process(inputs,[stereo]){
    const e=this.e
    if(this.count%4===0)e.poll()
    for(let n=0;n<stereo[0].length;n+=this.frames){
      let p=e.render()>>>2
      for(let i=n;i<n+this.frames;i++){
        stereo[0][i]=this.samples[p++]/32768
        stereo[1][i]=this.samples[p++]/32768
      }
    }
    if(this.count++%25===0){
      const s=snapshot(e);this.port.postMessage(s,[s.lcd.buffer])
      if(e.revision()!==this.rev){
        this.rev=e.revision()
        const saved=new Uint8Array(e.memory.buffer,e.flash(),1048576).slice()
        this.port.postMessage({saved},[saved.buffer])
      }
    }
    return true
  }
})
