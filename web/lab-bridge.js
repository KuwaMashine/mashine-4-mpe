// SPDX-License-Identifier: GPL-3.0-only
// Only read the version, diagnostics and project list, and transfer object 0.
// Never address a saved user slot, the bootloader or a firmware command here.
const tag=[240,125,70,76], ver='Mashine 4 MPE 0.5.4-lab', Undo='m4-presend'
const need=(v,s)=>{if(!v)throw Error(s)}
const same=(a,b)=>a.length===b.length&&a.every((v,j)=>v===b[j])
const u7=(v,n=5)=>Array.from({length:n},(_,j)=>(v>>>(7*j))&127)
const num=a=>a.reduce((r,v,j)=>r+v*2**(7*j),0)
function crc32(a){
 let c=-1
 for(let b of a){c^=b;for(let j=0;j<8;j++)c=(c>>>1)^((c&1)?0xedb88320:0)}
 return ~c>>>0
}
function wire(input,output){
 return (op,args=[])=>new Promise((resolve,reject)=>{
  function end(err,data){
   clearTimeout(timer);input.removeEventListener('midimessage',listen)
   if(err)reject(err);else resolve(data)
  }
  const prefix=[...tag,op]
  function listen({data}){
   if(same(data.slice(0,5),prefix)&&data.at(-1)===247)end(null,data.slice(5,-1))
  }
  let timer=setTimeout(()=>end(Error('No reply. Check USB and close other editors.')),4500)
  input.addEventListener('midimessage',listen)
  try{
   need(input.state==='connected'&&output.state==='connected','USB disconnected')
   output.send([...prefix,...args,247])
  }catch(e){end(e)}
 })
}
async function checkPeer(ask){
 const name=String.fromCharCode(...await ask(1)).split('\0')[0]
 need(name===ver,'Requires '+ver+'. Connected firmware is '+name)
 const d=await ask(105)
 need(d.length===60&&!num(d.slice(45,50)),'Stop playback on the FM-1 first.')
}
async function projectCrc(ask){
 const a=await ask(34)
 need(a[0]===0&&a.length===2+a[1]*11&&a[2]===0&&num(a.slice(3,8))===3840,'Unexpected set layout')
 return num(a.slice(8,13))
}
async function readWork(ask){
 const crc=await projectCrc(ask),bytes=[]
 for(let n=0;n<3840;n+=128){
  const pos=[...u7(n),...u7(128,2)],b=await ask(35,[0,...pos])
  need(same(b.slice(0,9),[0,0,...pos])&&b.length===156,'Invalid set reply')
  for(let i=9;i<b.length;i+=8)
   for(let j=0;j<7&&i+j+1<b.length;j++)bytes.push(b[i+j+1]|(((b[i]>>j)&1)<<7))
 }
 need(crc32(bytes)===crc&&bytes.length===3840,'Set checksum failed')
 return Uint8Array.from(bytes)
}
async function writeWork(ask,data,previous){
 await checkPeer(ask)
 need(await projectCrc(ask)===crc32(previous),'The device set changed. Read again.')
 need(data.length===3840,'Invalid project size')
 async function put(stage,bytes){
   need(same(await ask(36,[stage,0,...bytes]),[stage,0,0]),'Device declined transfer')
 }
 await put(0,[...u7(data.length),...u7(crc32(data))])
 for(let n=0;n<3840;n+=128){
   const out=u7(n),chunk=data.slice(n,n+128)
   for(let i=0;i<128;i+=7){
     let group=chunk.slice(i,i+7)
     out.push(group.reduce((m,b,k)=>m|((b>>7)<<k),0),...group.map(b=>b&127))
   }
   await put(1,out)
 }
 await checkPeer(ask)
 // LIST uses the device snapshot buffer. Do not issue it mid-upload.
 await put(2,[])
 await new Promise(r=>setTimeout(r,350))
 const after=await readWork(ask)
 need(same(after,data),'Sent, but readback differs. Check on the device before saving. Previous backup retained.')
}
function getBrowserSet(){
 return new Promise((ok,no)=>{
  const timer=setTimeout(()=>{node.port.removeEventListener('message',reply);no(Error('Browser audio stopped'))},3000)
  function reply({data}){if(data.copy){
    clearTimeout(timer);node.port.removeEventListener('message',reply);ok(data.copy)
  }}
  node.port.addEventListener('message',reply)
  node.port.postMessage(['copy'])
 })
}
function backupLink(){
 try{
  let raw=localStorage.getItem(Undo)
  if(!raw)return
  $('backup').href='data:application/octet-stream;base64,'+raw
  $('backup').hidden=false
 }catch{}
}
async function transfer(toDevice){
 const log=t=>$('result').textContent=t
 let input,output
 $('pull').disabled=$('push').disabled=true
 try{
  need(!state.fields[10],'Stop browser playback first.')
  await connect()
  const access=await navigator.requestMIDIAccess({sysex:true})
  function find(ports){
   let hits=Array.from(ports.values()).filter(p=>/^Clipper( \d+)?$/i.test(p.name)&&p.state==='connected')
   need(hits.length===1,'Connect exactly one FM-1 running '+ver+' over USB.')
   return hits[0]
  }
  input=find(access.inputs);output=find(access.outputs)
  await input.open();await output.open()
  const ask=wire(input,output)
  await checkPeer(ask)
  log('Reading working set. Keep hands off both panels.')
  const old=await readWork(ask)
  if(!toDevice){
    if(!confirm('Replace the unsaved browser set with the FM-1 working set?'))return log('Cancelled.')
    await send('upload',old)
    log('Device read verified. See import status above the panel.')
  }else{
    const data=await getBrowserSet()
    if(same(data,old))return log('Already identical. Nothing sent.')
    if(!confirm('Replace the FM-1 working set? This replaces the previous pre-send backup in this browser. No user slot is saved. Release notes and leave both panels alone.'))return log('Cancelled.')
    const backup=btoa(String.fromCharCode(...old))
    localStorage.setItem(Undo,backup)
    need(localStorage.getItem(Undo)===backup,'Backup failed. Nothing sent.')
    backupLink()
    log('Backup saved. Sending and reading back…')
    await writeWork(ask,data,old)
    log('Verified on FM-1. Tap SAVE on the unit to keep it in a slot.')
  }
 }catch(e){log(e.message)}
 finally{if(input)input.close();if(output)output.close();$('pull').disabled=$('push').disabled=false}
}
$('pull').onclick=()=>transfer(false)
$('push').onclick=()=>transfer(true)
backupLink()
