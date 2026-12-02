// SPDX-License-Identifier: GPL-3.0-only
import assert from "node:assert/strict";
import {readFileSync} from "node:fs";
import {createHash} from "node:crypto";
const file = name=>readFileSync(new URL(name,import.meta.url));
const mod = await WebAssembly.compile(file("mashine.wasm"));
assert.deepEqual(WebAssembly.Module.imports(mod),[]);
const packed=file("factory.bin"), sets=JSON.parse(file("factory.json"));
const manifest=JSON.parse(file("../../assets/beatbox-sets/index.json")).sets;
const hash=bytes=>createHash("sha256").update(bytes).digest("hex");
const bytes=i=>packed.subarray(i*3840,(i+1)*3840);
function scene(i){
  const e=new WebAssembly.Instance(mod,{}).exports;
  new Uint8Array(e.memory.buffer,e.project(),3840).set(bytes(i)); assert.equal(e.load(),1);
  return e;
}
function render(e,n) {
  const result=new Int32Array(n*e.frames()*2);
  for(let j=0;j<n;j++) result.set(new Int32Array(e.memory.buffer,e.render(),e.frames()*2),j*e.frames()*2);
  return result;
}
const peak=a=>a.reduce((p,x)=>Math.max(p,Math.abs(x)),0);
const rms=a=>Math.sqrt(a.reduce((p,x)=>p+x*x,0)/a.length);
assert.equal(sets.length,16);assert.equal(packed.length,16*3840);
for(const [i,entry] of sets.entries()) {
  assert.equal(hash(bytes(i)),manifest[i].sha256);
  const e=scene(i);
  assert.ok(e.scaleMask()>0&&e.root()<12);assert.equal(e.step(),-1);
  e.play(1);const sound=render(e,1650);
  assert.ok(rms(sound)>25,entry.name+" too quiet");assert.ok(peak(sound)<=32768,entry.name+" clipped integer output");
  assert.ok(e.step()>=0);assert.ok([0,1,3].some(k=>e.pattern(k)!==0));
  e.play(0);render(e,2);assert.equal(e.step(),-1);
}
const damaged=new WebAssembly.Instance(mod,{}).exports;
const view=new Uint8Array(damaged.memory.buffer,damaged.project(),3840);view.set(bytes(0));view[450]^=1;
assert.equal(damaged.load(),0);
const unique=new Set();
for(let i=0;i<32;i++){
  const e=scene(2);e.preset(i);
  const names=new Uint8Array(e.memory.buffer,e.presetName(i),64);
  unique.add(new TextDecoder().decode(names.subarray(0,names.indexOf(0))));
  assert.equal(e.leadValue(5),i);for(let m=0;m<4;m++)assert.ok(e.leadValue(m)>=0);
  e.midi(0x91,67,105);assert.ok(peak(render(e,410))>25,"silent patch "+i);
}
assert.equal(unique.size,32);
function live(change) {
  const e=scene(2);e.mode(0);e.midi(0x91,72,104);e.midi(0x92,79,91);render(e,175);
  change(e);return render(e,420);
}
const dry=live(()=>{});
for(const [name,change] of Object.entries({
  pitch:e=>e.midi(0xe1,0,68),pressure:e=>e.midi(0xd2,116,0),slide:e=>e.midi(0xb1,74,117),xmod:e=>e.xmod(127),
  released:e=>e.midi(0x81,72,0),arp:e=>e.mode(1)
})) assert.notEqual(hash(live(change)),hash(dry),name+" did not change the two-note performance");
const off=scene(2);off.play(1);[0,1,3].forEach(i=>off.gate(i,0));assert.ok(peak(render(off,1000))<3);
const playingA=scene(2),playingB=scene(2);
playingA.play(1);playingB.play(1);render(playingA,550);render(playingB,550);
playingA.panic();assert.equal(hash(render(playingA,900)),hash(render(playingB,900)),"killing live notes interrupted the groove");
for(const lane of [0,1,3]){
  const e=scene(2);[0,1,3].forEach(i=>e.gate(i,i===lane));e.play(1);assert.ok(peak(render(e,2400))>100,"silent backing "+lane);
}
let Processor;
globalThis.AudioWorkletProcessor=class {constructor(){this.messages=[];this.port={postMessage:m=>this.messages.push(m)};}};
globalThis.registerProcessor=(name,cls)=>{assert.equal(name,"mashine-four");Processor=cls;};
await import("./processor.js");
for(const rate of [44100,48000,96000]){
  globalThis.sampleRate=rate;
  const worklet=new Processor(),left=new Float32Array(128),right=new Float32Array(128);
  worklet.process([],[[left,right]]);assert.equal(peak(left),0);
  worklet.command({type:"load",module:mod,bytes:bytes(2),stamp:4});worklet.command({type:"play",value:1,stamp:4});
  const native=scene(2);native.play(1);let sum=0;
  for(let k=0;k<180;k++){
    worklet.process([],[[left,right]]);sum+=rms(left);
    if(rate===44100){
      const ref=render(native,4);
      for(let i=0;i<128;i++){assert.equal(left[i],ref[2*i]/32768);assert.equal(right[i],ref[2*i+1]/32768);}
    }
  }
  assert.ok(sum>1);assert.ok(worklet.messages.some(m=>m.type==="frame"&&m.step>=0&&peak(m.trace)>0));
  worklet.command({type:"play",value:0,stamp:3});assert.ok(worklet.api.step()>=0);
  worklet.command({type:"load",bytes:bytes(1),stamp:5});worklet.process([],[[left,right]]);assert.equal(worklet.api.step(),-1);
}
console.log("PASS · 16 exact projects, 32 audible presets, isolated backing, MIDI expression, X-MOD, live ARP, native stereo equality at 44.1 kHz, 48/96 kHz resampling and fresh set recall.");
