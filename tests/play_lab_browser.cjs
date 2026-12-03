// SPDX-License-Identifier: GPL-3.0-only
// From the repository root, after building the offline HTML and lab peer.
const {chromium}=require(process.env.PLAYWRIGHT_CORE||'playwright-core'), assert=require('assert')
;(async()=>{
 const browser=await chromium.launch({channel:'chrome',headless:true})
 try{
 const p=await browser.newPage({viewport:{width:1120,height:995}})
 p.setDefaultTimeout(4500)
 p.on('console',x=>console.log("console",x.text().slice(0,150)))
 p.on('pageerror',x=>console.log("err",String(x).slice(0,150)))
 p.on("dialog",d=>d.accept())
 await p.goto(require('url').pathToFileURL(require('path').resolve('build/Mashine 4 MPE Lab.html')).href)
 const inspect=async()=>{await p.waitForTimeout(280);console.log(await p.evaluate(()=>[$('notice').textContent,state.fields,state.name]))}
 await p.locator('#start').click();await inspect()
 await p.screenshot({path:'build/panel-shot.png'})
 await p.evaluate(()=>{window.meter=audio.createAnalyser();node.connect(meter)})
 async function sound(){
 let peak=await p.evaluate(async()=>{let block=new Float32Array(meter.fftSize),level=0;for(let i=0;i<10;i++){meter.getFloatTimeDomainData(block);level=Math.max(level,...block);await new Promise(r=>setTimeout(r,25))}return level})
 console.log('Peak',peak);assert(peak>0.002)
 }
 const press=async t=>p.locator('#buttons').getByText(t,{exact:true}).click({delay:70})
 await press('PLAY');await sound();await inspect()
 await p.keyboard.down('g')
 await p.waitForFunction(()=>!!state.fields[14])
 const white=p.locator('#keys button:not(.black)')
 await white.nth(1).click({delay:70})
 await p.waitForFunction(()=>state.parts[0][2]===1)
 await white.nth(1).click({delay:70})
 await white.nth(11).click({delay:70})
 await p.keyboard.up('g')
 await p.waitForFunction(()=>!state.fields[14] && !state.parts[0][2])
 await p.click('#notesoff');await p.waitForTimeout(150)
 assert(await p.evaluate(()=>state.fields[10]))
 await press('PLAY')
 // Both the original engine order and the editor selection must agree.
 await p.locator('[aria-label="ALGORITHM left"]').click()
 await p.waitForFunction(()=>state.fields[3]===16 && $('engine').value==='1')
 await p.locator('[aria-label="PRESETS left"]').click()
 await p.waitForFunction(()=>state.fields[3]===31 && $('sound').value==='31')
 await p.selectOption('#engine','2')
 await p.waitForFunction(()=>state.fields[3]===32 && $('sound').options.length===16)
 await p.selectOption('#sound','40')
 await p.waitForFunction(()=>state.fields[3]===40 && state.fields[6]===0)
 // P is the browser's momentary SEL. Start from Undertow's MacroLab backing.
 await p.locator('#start').focus()
 await p.keyboard.down('p')
 for(let i=0;i<2;i++)await p.locator('[aria-label="ALGORITHM left"]').click()
 await p.keyboard.up('p')
 await p.waitForFunction(()=>part===0 && state.fields[6]===1 && state.fields[3]===34)
 await p.locator('[aria-label="ALGORITHM right"]').click()
 await p.locator('[aria-label="PRESETS right"]').click()
 await p.waitForFunction(()=>part===0 && state.fields[3]===1)
 await press("SEL")
 await p.locator('[aria-label="ALGORITHM right"]').click()
 await press("EDIT")
 await p.waitForFunction(()=>part===1 && state.fields[6]===1 && state.fields[3]===37)
 await p.locator('[aria-label="ALGORITHM left"]').click()
 await p.locator('[aria-label="PRESETS left"]').click()
 await p.waitForFunction(()=>part===1 && state.fields[3]===31 && $('engine').value==='1')
 await p.screenshot({path:'build/chord-edit.png'})
 await press('HOME')
 await p.waitForFunction(()=>part===2 && state.fields[3]===40)
 await p.click('#init');await inspect()
 await p.selectOption('#sound','32')
 await p.waitForTimeout(180)
 await p.keyboard.down('a');await sound();await p.keyboard.up('a')
 await p.locator('#parts button').first().click()
 await p.waitForFunction(()=>part===3)
 await p.click('text=Step editor')
 await p.locator('#steps button').first().click();await inspect()
 assert((await p.evaluate(()=>state.pattern[0]))&1)
 const [file]=await Promise.all([p.waitForEvent('download'),p.click('#download')]);await file.saveAs('build/test-set.bin')
 await p.selectOption('#factory','6');await inspect();assert.equal(await p.evaluate(()=>state.name),'Slipstream')
 await p.setInputFiles('#file','build/test-set.bin');await inspect()
 await press('HOME')
 await p.keyboard.down('Shift');await p.waitForTimeout(480)
 for(let i=0;i<2;i++){await p.locator('[aria-label="SELECT right"]').click();await p.waitForTimeout(410)}
 await p.keyboard.up('Shift');await inspect()
 console.log('persist',await p.evaluate(()=>localStorage.getItem(STORE)?.length))
 assert(await p.evaluate(()=>!!localStorage.getItem(STORE)))
 await p.reload();await press('SAVE');await inspect()
 await press("SEL");await inspect()
 assert.equal(await p.evaluate(()=>state.fields[5]),100)
 const res=await p.evaluate(async(base64)=>{
 const peer=new WebAssembly.Instance(new WebAssembly.Module(Uint8Array.from(atob(base64),c=>c.charCodeAt(0)))).exports
 peer.boot(0)
 const port={name:'Clipper',state:'connected',open(){},close(){}}
 const input=Object.assign(new EventTarget(),port)
 let writes=0
 const output={...port,send(packet){
   if(packet[4]===36){if(packet[6]!==0)throw Error('not working project');writes++}
   new Uint8Array(peer.memory.buffer,peer.project(),packet.length-2).set(packet.slice(1,-1))
   const n=peer.call(packet.length-2),data=new Uint8Array(peer.memory.buffer,peer.reply(),n).slice()
   peer.render()
   input.dispatchEvent(Object.assign(new Event('midimessage'),{data}))
 }}
 navigator.requestMIDIAccess=async()=>({inputs:[input],outputs:[output]})
 await transfer(true)
 const sent=$('result').textContent
 peer.factory(8);peer.render()
 await transfer(false)
 const read=$('result').textContent
 peer.play(1);for(let i=0;i<64;i++)peer.render()
 await transfer(true)
 const playing=$('result').textContent
 let wrong
 try{await checkPeer(async()=>[65,66])}catch(e){wrong=e.message}
 return {sent,read,playing,wrong,writes}
},require('fs').readFileSync('build/peer.wasm').toString('base64'))
 console.log(res);assert(res.sent.startsWith('Verified'));assert(res.read.startsWith('Device read'));assert(res.playing.startsWith('Stop'));assert(res.wrong.startsWith('Requires'));assert.equal(res.writes,32)
 await p.setViewportSize({width:390,height:840});await p.screenshot({path:'build/phone.png',fullPage:true})
 await p.locator('a[href="#manual"]').click()
 assert(await p.evaluate(()=>document.querySelector('#manual').open && document.body.scrollWidth<=390))
 console.log('Phone manual passed')
 }finally{await browser.close()}
})().catch(e=>{console.error(String(e).slice(0,240));process.exitCode=1})
