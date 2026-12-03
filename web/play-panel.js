// SPDX-License-Identifier: GPL-3.0-only
const $=id=>document.getElementById(id), names=['Bass','Chords','Mashine','Drums'],modes=['Notes','Seq','Arp','Auto'],
      notes='C C♯ D E♭ E F F♯ G A♭ A B♭ B'.split(' '), tone=n=>notes[n%12]+(Math.floor(n/12)-1),
      engine=['Attractor','NoteFold','MacroLab'], screens=['Player','Sound','Part','FX','Sets'],
      ctx=document.querySelector('canvas').getContext('2d'), frame=ctx.createImageData(240,240)
const mod=new WebAssembly.Module(Uint8Array.from(atob(binary),c=>c.charCodeAt(0)))
const preview=new WebAssembly.Instance(mod).exports, STORE='kuwa-lab05-flash'
let saved
try{let t=localStorage.getItem(STORE)
  if(t&&atob(t).length===1048576)saved=Uint8Array.from(atob(t),c=>c.charCodeAt(0))
}catch{}
if(saved)new Uint8Array(preview.memory.buffer,preview.flash(),saved.length).set(saved)
preview.boot(!!saved)
let state,part,node,audio,gain,init,level=.52
const notice=s=>$('notice').textContent=s
function connect(){
 if(!init)init=(async()=>{
  audio=new AudioContext({sampleRate:44100,latencyHint:'interactive'})
  await audio.resume()
  const code=$('worklet').textContent
  await audio.audioWorklet.addModule('data:text/javascript;base64,'+btoa(code))
  node=new AudioWorkletNode(audio,'m4',{outputChannelCount:[2],processorOptions:{module:mod,saved}})
  node.onprocessorerror=()=>notice('Audio stopped. Reload to restart.')
  node.port.onmessage=({data:d})=>{
    if(d.lcd)update(d)
    if(d.notice)notice(d.notice)
    if(d.bin){
      const a=document.createElement('a');a.href=URL.createObjectURL(new Blob([d.bin]))
      a.download=(state.name||'Mashine Set')+'.bin';a.click();setTimeout(()=>URL.revokeObjectURL(a.href),5000)
    }
    if(d.saved){
      try{
        let chunks=[]
        for(let i=0;i<d.saved.length;i+=4096)chunks.push(String.fromCharCode(...d.saved.subarray(i,i+4096)))
        localStorage.setItem(STORE,btoa(chunks.join('')))
        notice('Browser bank updated · Export a copy to keep')
      }catch{notice('Local storage unavailable. Export this set before closing.')}
    }
  }
  gain=audio.createGain();gain.gain.value=level;node.connect(gain).connect(audio.destination)
  $('start').textContent='Audio on';notice('Audio on · MASTER controls listening level')
 })().catch(err=>{notice('Audio failure · '+err.message);init=null;throw err})
 else if(audio?.state==='suspended')audio.resume()
 return init
}
const send=(...args)=>connect().then(()=>node.port.postMessage(args))
$('start').onclick=connect
function stop(){if(init)send('stopAll');document.querySelectorAll('.lit').forEach(n=>n.classList.remove('lit'))}
$('panic').onclick=stop
$('notesoff').onclick=()=>send('notesOff')
window.onblur=stop
function option(id,list){list.forEach((s,j)=>$(id).add(new Option(s,j)))}
option('root',notes);option('method',modes);option('pitch',Array.from({length:121},(_,i)=>tone(i)))
option('drum',['Kick','Snare','Clap','Closed hat','Open hat','Low tom','Rim','Cowbell'])
option('shape',['Single','Minor triad','Major triad','Tie','Rest'])
for(let i=0;preview.scaleName(i);i++)$('scale').add(new Option(stringAt(preview,preview.scaleName(i)),i))
option('engine',engine)
function sounds(group){
  if($('sound').dataset.group==group)return
  $('sound').replaceChildren()
  $('sound').dataset.group=group
  for(let k=0;k<16;k++){
    let id=group*16+k
    $('sound').add(new Option(('0'+(k+1)).slice(-2)+'  '+stringAt(preview,preview.presetName(id)),id))
  }
}
option('factory',bank.map(s=>'F'+('0'+s.slot).slice(-2)+'  '+s.name+'  ·  '+s.style))
$('factory').add(new Option('Choose factory set…',-1))
$('factory').onchange=ev=>{if(+ev.target.value>=0&&confirm('Replace the working set? Export any edits first.')){stop();send('factory',+ev.target.value)} else update(state)}
$('init').onclick=()=>{if(confirm('Clear the working set and load dry instruments? Saved slots stay intact.')){stop();send('initSet')}}
$('open').onclick=()=>$('file').click()
$('download').onclick=()=>send('download')
$('file').onchange=async()=>{
 let f=$('file').files[0];$('file').value=''
 if(!f||f.size!==3840)return notice('Choose a native 3840-byte Mashine set.')
 let b=new Uint8Array(await f.arrayBuffer())
 if(!['LBB1','LBB2'].includes(String.fromCharCode(...b.slice(0,4))))return notice('Unrecognised set format')
 if(confirm('Replace the working set?')){stop();send('upload',b)}
}
$('midi').onclick=async()=>{
 try{
  await connect()
  const midi=await navigator.requestMIDIAccess({sysex:false}),s=$('ports')
  let input=null
  function devices(){
   s.replaceChildren(new Option('Choose controller…',''))
   for(const p of midi.inputs.values())s.add(new Option(p.name,p.id))
   if(input?.state==='connected')s.value=input.id
   else if(input){stop();input.onmidimessage=null;input=null}
  }
  s.onchange=()=>{
    stop();if(input)input.onmidimessage=null
    input=midi.inputs.get(s.value)
    if(input)input.onmidimessage=({data:[status,a,b=0]})=>{
      if(status>=128&&status<240)node.port.postMessage(['midi',status,a,b])
    }
  }
  s.hidden=false;$('midi').hidden=true;midi.onstatechange=devices;devices()
 }catch(e){notice('MIDI unavailable · Try Chrome or Edge and allow MIDI.')}
}
const buttonNames='FX SEL ENV LFO EDIT GLO HOME SAVE ARP SEQ PLAY REC OCT− OCT+'.split(' ')
const help=[
 'Tap for distortion, chorus, echo and shimmer. Tap again for detailed FX.',
 'Tap for Part. Hold with ALGORITHM on Player or Sound to pick a track. Tap again from Part for Sets. Tap in Sets to load the highlighted row.',
 'Envelope pages.', 'Modulation pages.',
 'Tap for Sound. Tap again for its next bank. Hold for erase controls.',
 'Tap for Global. Hold for mix levels, white keys 1–4 mute, 5–8 solo, 12 Mashine Notes Off. SELECT sets tempo.',
 'Back to Player. Hold for settings.', 'Tap for U01–16. Stop, hold SAVE, turn SELECT, pause, turn right to confirm. Release cancels.',
 'Tap for Arp. Play and hold keys or enable latch. Drums use rolls.',
 'Tap for Seq. Edit the selected pattern. Hold for step keys.',
 'Start or stop the shared clock.', 'Record into the selected pattern. Read the take prompt on the LCD.',
 'Octave down or back in menus.', 'Octave up.'
]
function button(parent,label,tip,act){
 const b=document.createElement('button');b.textContent=label;$(parent).append(b)
 if(tip){b.title=tip;b.onpointerenter=b.onfocus=()=>$('hint').textContent=b.title}
 if(act){
   b.onpointerdown=e=>{b.setPointerCapture(e.pointerId);b.classList.add('lit');act(1)}
   b.onlostpointercapture=()=>{b.classList.remove('lit');act(0)}
   b.onclick=e=>{if(e.detail===0&&!e.pointerType){act(1);setTimeout(()=>act(0),90)}}
 }
 return b
}
let dialLabels=[]
const colours=['#ffd066','#ffca8b','#cee6f6','#ffa483','#57b9ff','#72efc8','#ffd45b']
function makeDial(j,title){
 const d=document.createElement('div');d.className='dial';d.style.setProperty('--color',colours[j]||'#d1d6d7')
 d.innerHTML='<span class="cap">'+title+'</span><div class="turn"><button>−</button><button class="disc"></button><button>+</button></div><span class="detail"></span>'
 $(j<3?'left':'right').append(d)
 const [less,disc,more]=d.querySelectorAll('button')
 let pos=-22,y
 function rotate(n){
   if(j<0){
     level=Math.max(0,Math.min(1,level+n*.025))
     if(gain)gain.gain.setTargetAtTime(level,audio.currentTime,.01)
     pos=level*260-130
   }else {send('dial',j,n);pos+=n*13}
   disc.style.setProperty('--pos',pos+'deg')
 }
 less.onclick=()=>rotate(-1); more.onclick=()=>rotate(1)
 d.onwheel=e=>{e.preventDefault();if(e.deltaY)rotate(-Math.sign(e.deltaY))}
 disc.onpointerdown=e=>{disc.setPointerCapture(e.pointerId);y=e.clientY}
 disc.onpointermove=e=>{
   if(!disc.hasPointerCapture(e.pointerId))return
   const n=Math.trunc((y-e.clientY)/6);if(n){rotate(n);y-=n*6}
 }
 disc.onkeydown=e=>{if(e.key.startsWith('Arrow')){e.preventDefault();rotate(/Up|Right/.test(e.key)?1:-1)}}
 ;[less,disc,more].forEach((b,i)=>b.ariaLabel=title+[' left',' rotate',' right'][i])
 d.onpointerenter=d.onfocusin=()=>$('hint').textContent=title+' · '+d.title
 dialLabels[j]=(s,tip)=>{d.lastChild.textContent=s;d.title=tip||s}
}
makeDial(-1,'MASTER');makeDial(0,'SELECT');makeDial(2,'PRESETS');makeDial(1,'ALGORITHM')
for(let i=0;i<4;i++)makeDial(i+3,'K'+(i+1))
const panelButtons=buttonNames.map((name,i)=>button(i>=12?'left':'buttons',name,name+' · '+help[i],down=>send('buttons',i,down)))
const whiteKeys=[]
let whites=0
for(let i=0;i<27;i++){
 const black=[1,3,6,8,10].includes((i+5)%12)
 const b=button('keys',notes[(i+5)%12],'Focused part · Pitch follows octave and key mapping',down=>send('key',i,down))
 if(black)b.className='black'
 else whiteKeys.push([b,b.textContent,b.title])
 b.style.left=((black?whites-.5:whites++)*6.25+.29)+'%'
}
let pendingPart=null
const partButtons=[]
for(let k of [3,0,1,2]){
 let b=partButtons[k]=button('parts','');b.onclick=()=>{
    pendingPart=k
    document.querySelector('article').inert=true
    send('part',k).catch(()=>{pendingPart=null;document.querySelector('article').inert=false})
  }
}
function changed(id,run){$(id).onchange=()=>run(+$(id).value)}
changed('engine',v=>send('patch',part,v*16)); changed('sound',v=>send('patch',part,v));changed('method',v=>send('method',part,v))
;['root','scale','tempo'].forEach((id,i)=>changed(id,v=>send('param',i,v)))
$('hold').onclick=()=>send('param',3,1-state.fields[8])
$('enable').onclick=()=>send('gate',part,+!state.fields[2])
for(let i=0;i<16;i++){
 const b=button('steps','')
 b.onclick=()=>send('paint',part,+$('bar').value*16+i,+$('drum').value,+$('pitch').value,+$('shape').value)
}
let keysDown=new Set()
function keypress(e,down){
 if(down&&(e.repeat||e.ctrlKey||e.altKey||e.metaKey||['SELECT','INPUT'].includes(e.target.tagName)))return
 let key=e.key.toLowerCase()
 if(!down&&!keysDown.has(key))return
 if(down)keysDown.add(key);else keysDown.delete(key)
 if(key==='escape'){stop();return}
 if(key==='shift'||key==='g'||key==='p'){e.preventDefault();send('buttons',key==='shift'?7:key==='g'?5:1,+down);return}
 if(key===' '&&e.target.tagName!=='BUTTON'){e.preventDefault();send('buttons',10,+down);return}
 let i='awsedftgyhujk'.replace('g','v').indexOf(key)
 if(key.length===1&&i>=0)send('key',i+7,+down)
}
document.onkeydown=e=>keypress(e,true);document.onkeyup=e=>keypress(e,false)
const guidance=[
  'Play the selected part on the pads. MPE fingers play Mashine regardless of edit focus.',
  'Turn this part on and press PLAY. Use the step editor to fill an empty pattern.',
  'Hold notes, or enable Latch. For backing parts, turn the part on and press PLAY. Drum Arp repeats held pads.',
  'Turn the part on and press PLAY. Auto generates a beat or a pitched part following the global key and scale.'
]
function value(id,v){if(document.activeElement!==$(id))$(id).value=v}
function update(s){
 const old=part, priorMix=state?.fields[14]
 const [p,method,enabled,sound,scale,bpm,page,bankNo,held,len,running,factory,quick,step,mixing]=s.fields
 if(p===pendingPart){pendingPart=null;document.querySelector("article").inert=false}
 state=s;part=p
 for(let i=0;i<57600;i++){
   const x=s.lcd[i],v=(x>>8)|((x&255)<<8),j=i*4
   frame.data[j]=(v>>11)*255/31;frame.data[j+1]=((v>>5)&63)*255/63
   frame.data[j+2]=(v&31)*255/31;frame.data[j+3]=255
 }
 ctx.putImageData(frame,0,0)
 panelButtons[10].classList.toggle('lit',!!running)
 $('current').textContent=[s.name||'Working set',notes[s.root]+' '+$('scale').options[scale]?.text,bpm+' BPM',screens[page]||'Menu'].join('   /   ')
 value('factory',factory>=0&&bank[factory]?.name===s.name?factory:-1)
 dialLabels[-1]('Volume');dialLabels[2](p===3?'Voice':'Sound',(page===0||page===1)&&p!==3?'16 sounds in this engine':'Browse all sounds, or select a drum voice')
 dialLabels[1](page===4?'Bank':page===0||page===1?(p===3?'Circuit 8':'Engine'):'Part',page===0||page===1?'Engine · hold P (SEL) and turn to pick a track.':page===4?'Left for Factory. Right for User.':'Choose drums, bass, chords or lead')
 dialLabels[0](quick?'Confirm':['MPE mix',p===3?'Voice':'Bank','Mode','Space','Choose'][page]||'Page','Shift + turn for SAVE. G + turn for tempo.')
 const k=[['Drums','Bass','Chords','X-MOD'],s.knobs,['Key','Scale','Player','Level'],['Drive','Chorus','Echo','Shimmer'],['—','—','—','—']][page]
 for(let i=0;i<4;i++)dialLabels[i+3](k?.[i]||'See LCD',page===0&&i<3?'Right on. Left off.':null)
 if(mixing){
   dialLabels[0]('Tempo');dialLabels[1]('—');dialLabels[2]('—')
   for(let i=0;i<4;i++)dialLabels[i+3](names[(i+3)%4],'Mix level')
 }
 if(mixing!==priorMix)whiteKeys.forEach(([b,note,tip],j)=>{
   b.textContent=mixing?String(j+1):note
   b.title=!mixing?tip:j<8?(j<4?'Mute ':'Solo ')+names[(j+3)%4]:
      ({8:'Fill',9:'Fill next bar',11:'Mashine Notes Off',15:'Tap tempo'}[j]||'')
 })
 for(let i=0;i<4;i++){
   partButtons[i].textContent=names[i]+' · '+modes[s.parts[i][0]]+(s.parts[i][2]?['',' · mute',' · solo out',' · level 0'][s.parts[i][2]]:s.parts[i][1]||s.parts[i][0]===0?'':' · off')
   partButtons[i].classList.toggle('on',i===p)
 }
 if(p!==old){$('pitch').value=[36,60,67,36][p]+s.root;$('bar').value=0}
 value('root',s.root);value('scale',scale);value('tempo',bpm);value('method',method);value('engine',sound>>4);sounds(sound>>4);value('sound',sound)
 $('engine').hidden=$('sound').hidden=p===3;$('hold').hidden=p===3||method!==2;$('hold').classList.toggle('on',!!held)
 $('enable').hidden=p===2||method===0;$('enable').textContent=enabled?'Turn part off':'Turn part on'
 $('modehelp').textContent=guidance[method]
 $('drum').hidden=p!==3;$('shape').hidden=$('pitch').hidden=p===3
 if($('bar').options.length!==Math.ceil(len/16)){
  $('bar').replaceChildren()
  option('bar',Array.from({length:Math.ceil(len/16)},(_,i)=>i+1))
 }
 Array.from($('steps').children).forEach((b,i)=>{
  let x=+$('bar').value*16+i,v=s.pattern[x],hit=p===3?(v&(1<<+$('drum').value)):v>=0
  let text=p===3?(hit?'●':'·'):v===-2?'→':hit?tone(v%128)+(v>=128?'+'+(v>>7):''):'·'
  b.disabled=x>=len;b.classList.toggle('on',!!hit);b.classList.toggle('here',!!running&&x===step&&method===1)
  if(b.dataset.display!==x+text){b.innerHTML='<small>'+(x+1)+'</small>'+text;b.dataset.display=x+text}
 })
}
$('bar').onchange=$('drum').onchange=()=>update(state)
document.querySelector('a[href="#guide"]').onclick=()=>$('guide').open=true
$('instructions').innerHTML='<p>Drag a dial up or down, use its + and − buttons, or hover and scroll. Hold P for SEL while turning ALGORITHM to choose a track. Hold Shift for SAVE or G for GLO while turning SELECT. To play a chromatic octave type A W S E D F T V Y H U J K. Hold G for the four level knobs. White keys 1–4 mute, 5–8 solo and 12 releases Mashine notes. Escape stops everything. Click MIDI input and choose your controller for per-note expression.</p>'+
 '<p><b>Build from INIT.</b> Stop and choose Clean INIT. Choose your key, scale and tempo. Pick Drums and toggle kick on steps 1 and 9, snare on 5 and 13. Choose Bass and write a low root on 1, then ties to sustain. Choose Chords, select a minor or major triad and click step 1. Choose a Mashine sound and leave its player on Notes. Press HOME and PLAY. The three backing dials switch parts. K4 adds lead X-MOD.</p>'+
 '<p><b>On the FM-1</b> tap SEL for Part. Turn ALGORITHM to choose the part. K1 and K2 set global key and scale. K3 selects Notes, Seq, Arp or Auto. K4 mixes the part. Tap EDIT. ALGORITHM chooses the engine and PRESETS picks one of its 16 sounds. Turn SELECT for voice, tone and envelope controls. On Player, ALGORITHM changes the Mashine engine. PRESETS turns through its 16 sounds. SELECT mixes Mashine. On FX, SELECT changes both space sends. For tempo hold GLO and turn SELECT. MASTER is listening level.</p>'+
 '<p><b>Save or start over.</b> Stop first. Hold SAVE and turn SELECT right. Check the user slot shown. Pause a half second and turn right to save. Release to cancel. For INIT, turn left first, pause, then right. From a factory or resumed set, quick save looks for a free slot. Tap SAVE to choose a specific slot. On Sets, ALGORITHM left is Factory and right is User. SELECT highlights a row. SEL loads it.</p>'+
 '<p>These controls play this tab. Browser user slots live in local browser storage. Export a .bin copy to keep. MacroLab sets require 0.5-lab. USB set transfer is manual. The page cannot install firmware.</p>'+
 buttonNames.map((b,i)=>'<p><b>'+b+'</b> &nbsp;'+help[i]+'</p>').join('')
document.querySelector('a[href="#manual"]').onclick=()=>$('manual').open=true
update(snapshot(preview))
