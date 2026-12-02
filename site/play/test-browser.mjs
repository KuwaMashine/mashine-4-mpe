// SPDX-License-Identifier: GPL-3.0-only
// Serve site/ on localhost, then run with Playwright installed or PLAYWRIGHT_MODULE set.
import assert from "node:assert/strict";
import {mkdirSync} from "node:fs";
import {createRequire} from "node:module";
import {resolve} from "node:path";
const {chromium}=createRequire(import.meta.url)(process.env.PLAYWRIGHT_MODULE||"playwright");
const url=process.env.PLAY_URL||"http://localhost:8080/play/";
const out=resolve("build/browser-tests");mkdirSync(out,{recursive:true});
const browser=await chromium.launch({executablePath:process.env.CHROME_BIN});
try {
  const page=await browser.newPage({viewport:{width:1200,height:900}});
  const faults=[];page.on("pageerror",e=>faults.push(e.message));
  page.on("response",res=>{if(res.status()>=400) faults.push(res.url()+" "+res.status());});
  await page.addInitScript(()=>{
    window.commands=[];window.audioFrames=[];window.audioMessages=[];
    const Actual=window.AudioWorkletNode;
    window.AudioWorkletNode=class extends Actual {
      constructor(...args) {
        super(...args);window.testAudio=this;const p=this.port,post=p.postMessage.bind(p);
        p.postMessage=data=>{window.commands.push({...data,bytes:undefined,module:undefined});post(data);};
        p.addEventListener("message",e=>{if(window.audioMessages.length<8)window.audioMessages.push(e.data.type);if(e.data.type==="frame") {
          window.audioFrames.push({step:e.data.step,peak:Math.max(...e.data.trace.map(Math.abs))});
          if(window.audioFrames.length>100)window.audioFrames.shift();
        }});p.start();
      }
    };
    const port={id:"fake",name:"Virtual test keyboard",state:"connected"};
    const midi={inputs:new Map([[port.id,port]])};window.fake=port;window.fakeAccess=midi;
    Object.defineProperty(navigator,"requestMIDIAccess",{value:async options=>{
      if(options.sysex!==false)throw Error("Unexpected SysEx request");
      return midi;
    }});
  });
  await page.goto(url);
  await page.waitForFunction(()=>!document.querySelector("#play").disabled);
  assert.equal(await page.locator("#sets option").count(),16);assert.equal(await page.locator("#patch option").count(),32);
  await page.getByRole("button",{name:"Play groove"}).click();
  await page.waitForFunction(()=>window.audioFrames.some(x=>x.step>=1&&x.peak>.001),null,{timeout:7000}).catch(async e=>{
    console.error(await page.evaluate(()=>({status:document.querySelector("#status").textContent,phase:document.querySelector("#phase").textContent,context:window.testAudio?.context.state,time:window.testAudio?.context.currentTime,messages:window.audioMessages,cmd:window.commands.map(x=>x.type),frames:window.audioFrames.slice(-3)})),faults);throw e;
  });
  const peak=await page.evaluate(()=>Math.max(...window.audioFrames.map(f=>f.peak)));
  await page.screenshot({path:resolve(out,"web-instrument-desktop.png"),fullPage:true});
  await page.locator("#sets").selectOption("0");assert.equal(await page.locator("#arp").getAttribute("aria-pressed"),"true");
  await page.locator("#sets").selectOption("2");await page.locator("#faster").click();assert.equal(await page.locator("#bpm").inputValue(),"79");
  const gate=page.getByRole("button",{name:"Toggle bass backing track"});
  const before=await gate.getAttribute("aria-pressed");await gate.click();assert.notEqual(await gate.getAttribute("aria-pressed"),before);
  await page.getByRole("button",{name:"Stop groove"}).click();
  await page.keyboard.down("a");assert.ok(await page.locator(".pad.pressed").count());
  await page.keyboard.down("s");assert.equal(await page.locator(".pad.pressed").count(),2);
  await page.keyboard.up("a");assert.equal(await page.locator(".pad.pressed").count(),1);await page.keyboard.up("s");
  const pad=page.locator(".pad").first(),box=await pad.boundingBox();
  await page.mouse.move(box.x+8,box.y+20);await page.mouse.down();await page.mouse.move(box.x+42,box.y+2);
  assert.equal(await page.locator(".pad.pressed").count(),1);await page.mouse.up();
  assert.equal(await page.locator(".pad.pressed").count(),0);
  assert.ok(await page.evaluate(()=>window.commands.some(m=>m.type==="midi"&&(m.status>>4)===14&&(m.a+128*m.b)>8192)));
  await page.locator("#patch").selectOption("20");assert.equal(await page.locator("#engine-name").textContent(),"NoteFold");
  await page.locator("#edit summary").click();assert.equal(await page.locator("#macros label").count(),4);
  await page.locator("#xmod").fill("95");assert.equal(await page.locator("#mod-out").textContent(),"95");
  await page.locator("#midi summary").click();await page.locator("#enable-midi").click();await page.locator("#port").selectOption("fake");
  const msgs=await page.evaluate(()=>{
    const emit=(...data)=>window.fake.onmidimessage({data});
    const pos=window.commands.length;
    emit(0x91,60,100);emit(0x92,67,90);emit(0xe1,0,71);emit(0xd2,93);emit(0xb2,74,48);
    emit(0xb1,64,127);emit(0x81,60,0);emit(0xb1,64,0);emit(0x82,67,0);
    return window.commands.slice(pos).filter(m=>m.type==="midi").map(m=>[m.status,m.a,m.b]);
  });
  for(const expected of [[0x91,60,100],[0x92,67,90],[0xe1,0,71],[0xd2,93,0],[0xb2,74,48],[0xb1,64,127],[0x81,60,0],[0xb1,64,0],[0x82,67,0]]) {
    assert.ok(msgs.some(m=>m.join()===expected.join()),"Missing MIDI "+expected);
  }
  await page.evaluate(()=>{window.fake.onmidimessage({data:[0x90,64,100]});window.fake.state="disconnected";window.fakeAccess.onstatechange();});
  assert.match(await page.locator("#status").textContent(),/disconnected/);
  assert.equal(await page.locator(".pad.pressed").count(),0);
  await page.locator("#midi summary").click();await page.locator("#edit summary").click();
  await page.setViewportSize({width:390,height:860});
  assert.ok(await page.evaluate(()=>document.documentElement.scrollWidth<=innerWidth));
  await page.screenshot({path:resolve(out,"web-instrument-mobile.png"),fullPage:true});
  const client=await page.context().newCDPSession(page);
  await client.send("Emulation.setTouchEmulationEnabled",{enabled:true,maxTouchPoints:5});
  const points=await page.locator(".pad").evaluateAll(pads=>[pads[7],pads[9]].map((p,i)=>{
    const r=p.getBoundingClientRect();return {x:r.left+r.width/2,y:r.top+r.height/2,id:i+1,force:.45};
  }));
  await client.send("Input.dispatchTouchEvent",{type:"touchStart",touchPoints:[points[0]]});
  await client.send("Input.dispatchTouchEvent",{type:"touchStart",touchPoints:points});
  assert.equal(await page.locator(".pad.pressed").count(),2);
  points[0].x+=16;points[0].y-=9;points[0].force=.85;
  await client.send("Input.dispatchTouchEvent",{type:"touchMove",touchPoints:points});
  await client.send("Input.dispatchTouchEvent",{type:"touchEnd",touchPoints:[]});
  assert.equal(await page.locator(".pad.pressed").count(),0);
  assert.ok(await page.evaluate(()=>window.commands.some(m=>m.type==="midi"&&(m.status>>4)===13&&m.a>100)));
  await page.getByRole("button",{name:"Play groove"}).click();await page.keyboard.down("a");
  await page.evaluate(()=>window.dispatchEvent(new Event("blur")));
  assert.equal(await page.locator(".pad.pressed").count(),0);assert.equal(await page.locator("#play-text").textContent(),"Play groove");
  await page.keyboard.up("a");assert.deepEqual(faults,[]);
  console.log("PASS · real Chromium audio peak "+peak.toFixed(4)+", transport, set changes, MPE pressure/bend/slide/pedal, hot-unplug, two-finger touch/pressure, mouse drag, macros, typing, focus cleanup, mobile and desktop.");
} finally {await browser.close();}
