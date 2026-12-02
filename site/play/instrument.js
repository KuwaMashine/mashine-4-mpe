// SPDX-License-Identifier: GPL-3.0-only
const $ = id => document.getElementById(id);
const clamp = (n,lo,hi) => Math.max(lo,Math.min(hi,n));
const rows = [{id:3,name:"Drums",color:"#ff995c"},{id:0,name:"Bass",color:"#81beee"},{id:1,name:"Chords",color:"#9ed894"}];
const keys = ["qwertyu","asdfghj"], pitches = ["C","C♯","D","E♭","E","F","F♯","G","A♭","A","B♭","B"];
const engineNames = ["Attractor","NoteFold"];
const macroNames = [["Mix","Ratio","Chaos","Fold"],["Pair","Group","Energy","Fold"]];
const state = {stamp:0,scene:2,playing:false,octave:4,step:-1,voices:new Map(),pending:[],gates:{},macros:[],patched:false};
let catalog,bank,module,inspect,ctx,node,starting,ports,currentPort,lastTrace=null,traceStart=0;
const channelExpression = new Map();
const channelDown = new Map();
let managerPedal=false;
const message = (text,error=false) => { $("status").textContent=text; $("status").classList.toggle("error",error); };
const titleCase = text => text.toLowerCase().replace(/\b\w/g,c=>c.toUpperCase());
const bytesFor = index => bank.subarray(index*3840,(index+1)*3840);
const command = (type,values={}) => node?.port.postMessage({type,...values,stamp:state.stamp});
function sendMidi(status,a,b=0) {
  const data={type:"midi",status,a,b,stamp:state.stamp};
  if (node) node.port.postMessage(data);
  else if (state.pending.length<512) state.pending.push(data);
  else { state.pending=[]; state.voices.clear(); highlight(); }
}
function readString(api,ptr) {
  const view=new Uint8Array(api.memory.buffer,ptr,64);
  return new TextDecoder().decode(view.subarray(0,view.indexOf(0)));
}
async function checkedFetch(url,kind) {
  const r=await fetch(url);
  if (!r.ok) throw Error(url+" could not be loaded ("+r.status+").");
  return r[kind]();
}
function syncScene() {
  if (!node) return;
  command("load",{module,bytes:bytesFor(state.scene)});
  if (state.patched) command("preset",{value:state.patch});
  command("tempo",{value:state.tempo});
  for (const {id} of rows) command("gate",{lane:id,value:+state.gates[id]});
  if (state.modeChanged) command("mode",{value:+state.arp});
  command("xmod",{value:state.xmod});
  state.macros.forEach((value,index)=>command("macro",{index,value}));
  if (state.playing) command("play",{value:1});
  for (const event of state.pending.splice(0)) if (event.stamp===state.stamp) node.port.postMessage(event);
}
function receive({data:m}) {
  if (m.type==="error") { message(m.message,true); setPlaying(false); return; }
  if (m.stamp!==state.stamp) return;
  if (m.type==="frame") {
    state.step=m.step; state.patterns=m.patterns; lastTrace=m.trace; traceStart=m.start;
    drawSteps(); drawScope();
  }
}
function openAudio() {
  if (!module) return;
  const fail = e => {
    setPlaying(false); allOff();
    message("Audio could not start. Open this page over HTTPS or localhost and tap Play again. "+e.message,true);
  };
  try {
    if (!ctx) {
      const AC=window.AudioContext||window.webkitAudioContext;
      if (!AC) throw Error("This browser has no Web Audio support.");
      try { ctx=new AC({latencyHint:"interactive",sampleRate:44100}); }
      catch { ctx=new AC({latencyHint:"interactive"}); }
    }
    const resumed=ctx.resume();
    if (!node && !starting) {
      starting=(async()=>{
        if (!ctx.audioWorklet) throw Error("AudioWorklet is unavailable.");
        await ctx.audioWorklet.addModule("processor.js");
        await resumed;
        node=new AudioWorkletNode(ctx,"mashine-four",{numberOfInputs:0,numberOfOutputs:1,outputChannelCount:[2]});
        node.port.onmessage=receive;
        node.onprocessorerror=()=>{
          node.disconnect(); node=null;
          fail(Error("The audio processor stopped."));
        };
        node.connect(ctx.destination); syncScene();
      })().catch(fail).finally(()=>{starting=null;});
    } else resumed.catch(fail);
  } catch (e) { fail(e); }
}
function setPlaying(on) {
  state.playing=on; command("play",{value:+on});
  $("play").classList.toggle("running",on); $("play").setAttribute("aria-pressed",String(on));
  $("play-text").textContent=on?"Stop groove":"Play groove";
  $("play").querySelector(".play-icon").textContent=on?"■":"▶";
  if (!on) {state.step=-1;drawSteps();}
}
function transport() {openAudio();setPlaying(!state.playing);}
function tempo(value) {
  state.tempo=clamp(Math.round(Number(value)||state.tempo),40,240);
  $("bpm").value=state.tempo;command("tempo",{value:state.tempo});
}
function drawSteps() {
  if (!state.patterns) return;
  rows.forEach((row,i)=>{
    row.el.classList.toggle("muted",!state.gates[row.id]);
    row.gate.setAttribute("aria-pressed",String(!!state.gates[row.id]));
    row.cells.forEach((c,j)=>{
      c.classList.toggle("hit",!!(state.patterns[i]&(1<<j)));
      c.classList.toggle("here",state.playing&&j===state.step);
    });
  });
  $("phase").textContent=state.playing&&state.step>=0?"STEP "+String(state.step+1).padStart(2,"0"):
    state.voices.size?"LEAD":"STANDBY";
}
function drawScope() {
  const canvas=$("scope"),g=canvas.getContext("2d"),w=canvas.width,h=canvas.height;
  g.clearRect(0,0,w,h);g.strokeStyle="#26392a";g.lineWidth=1;g.beginPath();
  for(let x=0;x<w;x+=w/8){g.moveTo(x,0);g.lineTo(x,h);}
  for(let y=h/6;y<h;y+=h/3){g.moveTo(0,y);g.lineTo(w,y);}
  g.stroke(); g.strokeStyle=state.voices.size?"#efbd6d":"#b2df93";g.lineWidth=2.6;g.beginPath();
  for(let i=0;i<64;i++){
    const v=lastTrace?.[(traceStart+i)&63]||0, x=i*w/63, y=h/2-clamp(v*1.55,-1,1)*h*.46;
    if(i===0) g.moveTo(x,y);else g.lineTo(x,y);
  }
  g.stroke();
}
function makeLanes() {
  for(const row of rows){
    const el=document.createElement("div"),gate=document.createElement("button"),steps=document.createElement("div");
    el.className="lane";el.style.setProperty("--lane",row.color);gate.className="gate";gate.textContent=row.name;
    gate.setAttribute("aria-label","Toggle "+row.name.toLowerCase()+" backing track");
    steps.className="steps";steps.setAttribute("aria-hidden","true");
    gate.onclick=()=>{state.gates[row.id]=!state.gates[row.id];command("gate",{lane:row.id,value:+state.gates[row.id]});drawSteps();};
    row.cells=Array.from({length:16},()=>steps.appendChild(Object.assign(document.createElement("i"),{className:"cell"})));
    row.el=el;row.gate=gate;el.append(gate,steps);$("lane-list").append(el);
  }
}
function renderPatch() {
  state.patch=inspect.leadValue(5); state.xmod=inspect.leadValue(4);
  state.macros=Array.from({length:4},(_,i)=>inspect.leadValue(i));
  const eng=state.patch>>4;
  $("patch").value=state.patch;$("engine-name").textContent=engineNames[eng];
  $("mod-out").value=state.xmod;$("xmod").value=state.xmod;
  $("macros").replaceChildren();
  macroNames[eng].forEach((name,index)=>{
    const label=document.createElement("label"),out=document.createElement("output"),input=document.createElement("input");
    out.value=state.macros[index];input.type="range";input.min=0;input.max=(!eng&&index===1)?6:127;
    input.value=state.macros[index];input.setAttribute("aria-label",name);label.append(name,out,input);$("macros").append(label);
    input.oninput=()=>{out.value=input.value;state.macros[index]=+input.value;command("macro",{index,value:+input.value});};
  });
}
function drawMode() {
  $("notes").setAttribute("aria-pressed",String(!state.arp));$("arp").setAttribute("aria-pressed",String(state.arp));
}
function selectScene(index) {
  allOff();state.stamp++;state.scene=index;state.patched=false;state.modeChanged=false;
  const row=catalog[index],bytes=bytesFor(index);
  inspect=new WebAssembly.Instance(module,{}).exports;
  new Uint8Array(inspect.memory.buffer,inspect.project(),3840).set(bytes);
  if(!inspect.load()) throw Error("Could not validate "+row.name+".");
  state.arp=inspect.leadValue(6)===2;state.tempo=row.bpm;
  rows.forEach(({id})=>state.gates[id]=!!(bytes[75]&(1<<id)));
  state.patterns=rows.map(({id})=>inspect.pattern(id));state.step=-1;lastTrace=null;
  $("sets").value=index;$("bpm").value=state.tempo;$("set-key").textContent=row.key;$("set-style").textContent=row.style;
  renderPatch();drawMode();drawPads();drawSteps();drawScope();syncScene();
  message(row.name+" · "+row.key+" · "+row.bpm+" BPM");
}
function slotFor(preferred=0) {
  const used=new Set([...state.voices.values()].map(v=>v.ch));
  for(const expr of channelExpression.values()) if(expr.slot) used.add(expr.slot);
  if(preferred&&!used.has(preferred)) return preferred;
  for(let ch=15;ch>=1;ch--) if(!used.has(ch)) return ch;
  return 0;
}
function press(token,note,velocity,expression={},preferred=0) {
  lift(token);
  const ch=expression.slot||slotFor(preferred); if(!ch) return 0;
  state.voices.set(token,{ch,note});
  const bend=expression.bend??8192;
  sendMidi(0xe0|ch,bend&127,bend>>7);sendMidi(0xb0|ch,74,expression.slide??64);
  sendMidi(0xd0|ch,expression.pressure??0);sendMidi(0xb0|ch,64,expression.pedal?127:0);
  sendMidi(0x90|ch,note,clamp(Math.round(velocity),1,127));highlight();return ch;
}
function lift(token) {
  const v=state.voices.get(token);if(!v) return;
  sendMidi(0x80|v.ch,v.note);state.voices.delete(token);highlight();
}
function highlight() {
  const down=new Set([...state.voices.values()].map(v=>v.note));
  for(const pad of $("pads").children) pad.classList.toggle("pressed",down.has(+pad.dataset.note));
}
function allOff() {
  state.voices.clear();state.pending=[];channelDown.clear();channelExpression.clear();managerPedal=false;command("panic");highlight();
}
function drawPads() {
  const intervals=Array.from({length:12},(_,i)=>i).filter(i=>inspect.scaleMask()&(1<<i));
  if(!intervals.length) intervals.push(0,2,4,5,7,9,11);
  $("oct").textContent="Oct "+state.octave;$("pads").replaceChildren();
  const base=(state.octave+1)*12+inspect.root();
  keys.forEach((letters,row)=>[...letters].forEach((letter,i)=>{
    const note=base+(1-row)*12+intervals[i%intervals.length]+12*Math.floor(i/intervals.length);
    const name=pitches[note%12]+(Math.floor(note/12)-1);
    const pad=document.createElement("button"),pitch=document.createElement("b"),key=document.createElement("kbd");
    pad.className="pad"+(i===0?" root":"");pad.dataset.note=note;pad.dataset.key=letter;
    pad.setAttribute("aria-label",name+", keyboard "+letter.toUpperCase());pitch.textContent=name;key.textContent=letter.toUpperCase();
    pad.append(pitch,key);$("pads").append(pad);
    pad.onpointerdown=e=>{
      if(e.button!==0) return;
      e.preventDefault();openAudio();pad.setPointerCapture(e.pointerId);
      const token="p"+e.pointerId,pressure=e.pointerType==="mouse"?55:clamp(Math.round((e.pressure||.45)*127),1,127);
      press(token,note,94,{pressure});
      const v=state.voices.get(token);if(v) Object.assign(v,{x:e.clientX,y:e.clientY});
    };
    pad.onpointermove=e=>{
      const v=state.voices.get("p"+e.pointerId);if(!v) return;
      const box=pad.getBoundingClientRect(),dx=(e.clientX-v.x)/box.width,dy=(v.y-e.clientY)/box.height;
      const bend=clamp(Math.round(8192+dx*2*8192/48),0,16383);
      sendMidi(0xe0|v.ch,bend&127,bend>>7);sendMidi(0xb0|v.ch,74,clamp(Math.round(64+dy*90),0,127));
      sendMidi(0xd0|v.ch,clamp(Math.round(e.pointerType==="mouse"?55+dy*40:(e.pressure||.4)*127),0,127));
    };
    pad.onpointerup=pad.onpointercancel=pad.onlostpointercapture=e=>lift("p"+e.pointerId);
    pad.onclick=e=>{if(e.detail===0){openAudio();const token="accessible"+letter;press(token,note,94,{pressure:55});setTimeout(()=>lift(token),230);}};
  }));
}
function rawMIDI({data}) {
  const [status,a=0,b=0]=data,kind=status>>4,ch=status&15;
  if(kind<8||kind>14) return;
  const member=ch>0,token=member?"m"+ch:"n"+a;
  const ex=channelExpression.get(ch)||{};channelExpression.set(ch,ex);
  if(kind===9&&b){
    const slot=press(token,a,b,member?ex:{slide:ex.slide},ch);
    if(slot){if(member) ex.slot=slot;channelDown.set(token,a);}
    return;
  }
  if(kind===8||kind===9){
    if(channelDown.get(token)===a){
      lift(token);channelDown.delete(token);if(member&&!ex.pedal&&!managerPedal) delete ex.slot;
    }
    return;
  }
  if(kind===11&&(a===120||a===123)){
    if(member){if(ex.slot) sendMidi(0xb0|ex.slot,a,b);lift(token);channelDown.delete(token);channelExpression.delete(ch);}
    else allOff();
    return;
  }
  if(kind===14) ex.bend=a+(b<<7);
  else if(kind===13) ex.pressure=a;
  else if(kind===11&&a===74) ex.slide=b;
  else if(kind===11&&a===64){ex.pedal=b>=64;if(!member) managerPedal=ex.pedal;}
  else return;
  if(member){
    if(ex.slot) sendMidi((kind<<4)|ex.slot,a,b);
    if(!ex.pedal&&!managerPedal&&!channelDown.has(token)) delete ex.slot;
  } else if(kind===11&&a===74){
    for(const [key,v] of state.voices) if(key.startsWith("n")) sendMidi(0xb0|v.ch,74,b);
  } else {
    sendMidi(kind<<4,a,b);
    if(kind===11&&a===64&&!managerPedal) for(const [id,expr] of channelExpression) {
      if(!expr.pedal&&!channelDown.has("m"+id)) delete expr.slot;
    }
  }
}
function bindPort(id) {
  if(currentPort) {currentPort.onmidimessage=null;allOff();}
  currentPort=ports?.inputs.get(id)||null;
  if(currentPort){currentPort.onmidimessage=rawMIDI;message("MIDI input · "+currentPort.name);}
}
function listPorts() {
  const select=$("port"),old=currentPort?.id;select.replaceChildren(new Option("Choose a controller",""));
  for(const p of ports.inputs.values()) if(p.state!=="disconnected") select.add(new Option(p.name||"MIDI input",p.id));
  if(old&&[...select.options].some(o=>o.value===old)) select.value=old;
  else if(old){bindPort("");message("MIDI input disconnected. Select another controller.");}
  select.disabled=select.options.length<2;
}
async function enableMidi() {
  openAudio();
  if(!navigator.requestMIDIAccess){message("Web MIDI is unavailable here. Play with the pads or letter keys.",true);return;}
  try {
    ports=await navigator.requestMIDIAccess({sysex:false});
    ports.onstatechange=listPorts;listPorts();$("enable-midi").textContent="Refresh inputs";
    message($("port").disabled?"No MIDI inputs found. Connect a controller or play the pads.":"Choose a MIDI controller from the list.");
  } catch(e) {message("MIDI access was unavailable. "+e.message,true);}
}
function events() {
  $("play").onclick=transport;$("sets").onchange=e=>selectScene(+e.target.value);
  $("slower").onclick=()=>tempo(state.tempo-1);$("faster").onclick=()=>tempo(state.tempo+1);$("bpm").onchange=e=>tempo(e.target.value);
  $("patch").onchange=e=>{allOff();state.patched=true;inspect.preset(+e.target.value);renderPatch();command("preset",{value:state.patch});};
  for(const id of ["arp","notes"]) $(id).onclick=()=>{
    allOff();state.arp=id==="arp";state.modeChanged=true;drawMode();command("mode",{value:+state.arp});
  };
  $("xmod").oninput=e=>{state.xmod=+e.target.value;$("mod-out").value=state.xmod;command("xmod",{value:state.xmod});};
  for(const [id,delta] of [["octdn",-1],["octup",1]]) $(id).onclick=()=>{
    allOff();state.octave=clamp(state.octave+delta,1,6);drawPads();
  };
  $("enable-midi").onclick=enableMidi;$("port").onchange=e=>bindPort(e.target.value);
  $("panic").onclick=()=>{allOff();message("All live notes released.");};
  window.addEventListener("keydown",e=>{
    if(e.repeat||e.altKey||e.ctrlKey||e.metaKey||["SELECT","INPUT","TEXTAREA","SUMMARY"].includes(e.target.tagName)) return;
    const key=e.key.toLowerCase();
    if(key===" "&&e.target.tagName!=="BUTTON"){e.preventDefault();transport();return;}
    if(!keys.some(row=>row.includes(key))||key.length!==1) return;
    const pad=$("pads").querySelector('[data-key="'+key+'"]');if(!pad)return;
    e.preventDefault();openAudio();press("k"+key,+pad.dataset.note,95,{pressure:55});
  });
  window.addEventListener("keyup",e=>lift("k"+e.key.toLowerCase()));
  const quiet=()=>{allOff();setPlaying(false);};
  window.addEventListener("blur",quiet);window.addEventListener("pagehide",quiet);
  document.addEventListener("visibilitychange",()=>{if(document.hidden) quiet();});
}
async function boot() {
  makeLanes();drawScope();
  const [sets,packed,wasm]=await Promise.all([checkedFetch("factory.json","json"),checkedFetch("factory.bin","arrayBuffer"),checkedFetch("mashine.wasm","arrayBuffer")]);
  if(sets.length!==16||packed.byteLength!==16*3840) throw Error("The factory bank is incomplete.");
  module=await WebAssembly.compile(wasm);bank=new Uint8Array(packed);catalog=sets;
  catalog.forEach((row,i)=>$("sets").add(new Option("F"+String(i+1).padStart(2,"0")+" · "+row.name,i)));
  selectScene(2);
  engineNames.forEach((name,eng)=>{
    const group=document.createElement("optgroup");group.label=name;
    for(let i=0;i<16;i++){const id=eng*16+i;group.append(new Option(titleCase(readString(inspect,inspect.presetName(id))),id));}
    $("patch").append(group);
  });
  $("patch").value=state.patch;
  for(const el of document.querySelectorAll("button:disabled,input:disabled,select:disabled")) if(el.id!=="port")el.disabled=false;
  events();
}
boot().catch(e=>message("The instrument could not load. "+e.message,true));
