// SPDX-License-Identifier: GPL-3.0-only
class MashineProcessor extends AudioWorkletProcessor {
  constructor() {
    super();
    this.api = null;
    this.trace = new Float32Array(64);
    this.ticks = this.pos = this.samples = 0;
    this.port.onmessage = ({data}) => {
      try { this.command(data); }
      catch (e) { this.api = null; this.port.postMessage({type:"error",message:e.message}); }
    };
  }
  command(m) {
    if (m.type === "load") {
      if (m.module) this.module = m.module;
      const api = new WebAssembly.Instance(this.module,{}).exports;
      new Uint8Array(api.memory.buffer,api.project(),3840).set(m.bytes);
      if (!api.load()) throw Error("The factory project failed its checksum.");
      this.api = api;
      this.buffer = null;
      this.frames = api.frames();
      this.phase = 1;
      this.left = this.right = this.prevL = this.prevR = 0;
      this.ticks = 0;
      this.stamp = m.stamp;
      this.port.postMessage({type:"loaded",stamp:m.stamp});
      return;
    }
    const e = this.api;
    if (!e || m.stamp !== this.stamp) return;
    switch (m.type) {
      case "play": e.play(m.value); break;
      case "tempo": e.tempo(m.value); break;
      case "gate": e.gate(m.lane,m.value); break;
      case "xmod": e.xmod(m.value); break;
      case "macro": e.macro(m.index,m.value); break;
      case "mode": e.mode(m.value); break;
      case "preset": e.preset(m.value); break;
      case "midi": e.midi(m.status,m.a,m.b); break;
      case "panic": e.panic(); break;
    }
  }
  advance() {
    if (!this.buffer || this.pos === this.frames) {
      const ptr = this.api.render();
      if (!this.buffer) this.buffer = new Int32Array(this.api.memory.buffer,ptr,this.frames*2);
      this.pos = 0;
    }
    this.left = this.buffer[2*this.pos]/32768;
    this.right = this.buffer[2*this.pos+1]/32768;
    this.pos++;
  }
  process(inputs,outputs) {
    const [l,r] = outputs[0];
    if (!this.api || !l || !r) return true;
    const ratio = 44100/sampleRate;
    for (let i=0;i<l.length;i++) {
      if (ratio===1) {
        this.advance(); l[i]=this.left; r[i]=this.right;
      } else {
        while (this.phase>=1) {
          this.prevL=this.left; this.prevR=this.right; this.advance(); this.phase--;
        }
        l[i]=this.prevL+(this.left-this.prevL)*this.phase;
        r[i]=this.prevR+(this.right-this.prevR)*this.phase;
        this.phase+=ratio;
      }
      if ((this.samples++ & 7)===0) this.trace[(this.samples>>3)&63]=(l[i]+r[i])*.5;
    }
    if ((this.ticks+=l.length)>=sampleRate/24) {
      this.ticks=0;
      this.port.postMessage({type:"frame",stamp:this.stamp,step:this.api.step(),
        patterns:[3,0,1].map(lane=>this.api.pattern(lane)),trace:this.trace,start:(this.samples>>3)+1});
    }
    return true;
  }
}
registerProcessor("mashine-four",MashineProcessor);
