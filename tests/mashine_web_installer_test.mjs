// SPDX-License-Identifier: GPL-3.0-only
// Run from any directory with node tests/mashine_web_installer_test.mjs.
// Only the UI's MIDI adapter is simulated. The release bytes and metadata are real.
import assert from "node:assert/strict";
import { readFile } from "node:fs/promises";
import { createHash, webcrypto } from "node:crypto";
import vm from "node:vm";
import test from "node:test";

const root = new URL("../site/install/", import.meta.url);
const read = (name, encoding) => readFile(new URL(name, root), encoding);
const source = (await read("install.js", "utf8")).replace(/^import .*?;$/gm, "");
const html = await read("index.html", "utf8");
const bytes = await read("mashine-4-mpe-0.4.3.fwsc");
const sha = createHash("sha256").update(bytes).digest("hex");
const packageModule = await read("fm1pkg.js", "base64");
const { productOf, logicalImage, STOCK_FM1 } = await import("data:text/javascript;base64," + packageModule);
const version = "Mashine 4 MPE 0.4.3";

function simulate(options = {}) {
  const elements = new Map();
  function get(id) {
    if (!elements.has(id)) elements.set(id, { textContent:"", addEventListener(event,fn) { this[event] = fn; } });
    return elements.get(id);
  }
  const memory = new Map(options.resume ? [[sha,String(Date.now())]] : []);
  const log = [], confirmations = [];
  let closed = 0, infoQueries = 0, connectionListener;
  const input = {name:options.port || "Clipper",state:"connected",close:async()=>{closed++;}}, output = {...input};
  const access = {inputs:[input],outputs:[output],addEventListener(_,fn){connectionListener=fn;}};
  if (options.multiple) access.inputs.push({...input});
  let id = options.id || (options.resume ? "ota-FM-1_900" : "FM-1_900");
  let name = options.name ?? "FELUCCA BEATBOX 0.4.2";
  function swap() { access.inputs=[{...input}]; access.outputs=[{...output}]; }
  const link = {close(){},drain(){},send(data) {
    assert.deepEqual(Array.from(data),[240,125,70,76,1,247]);
    infoQueries++;
    return true;
  },async read() { return [240,125,70,76,1,...Buffer.from(name,"ascii"),0,247]; }};
  class Updater {
    constructor(ports){ this.access = ports; }
    async find(filter){
      const identity = {text:id,model:id.split("_")[0]};
      return filter && !filter(identity) ? null : {id:identity,name:this.access.inputs[0].name,link};
    }
    async write(ota) { log.push(ota.id.text); return {finished:true}; }
    async install(image, product, stage) {
      assert.equal(image.length,bytes.length - 20);
      const found = await this.find(r=>r.model==="FM-1");
      if (!found) throw Error("FM-1 disconnected");
      stage("start",id);
      await this.write({id:{text:options.foreign ? "ota-FM-1_015" : "ota-FM-1_900"},link},image,stage);
      access.inputs=[{...input,name:"Clipper"}]; access.outputs=[{...output,name:"Clipper"}];
      id = product; name = options.wrongReturn ? "FELUCCA BEATBOX 0.4.2" : version;
    }
    async resume(image,stage,{product}) {
      const found = await this.find(r=>r.model.startsWith("ota-"));
      if (!found) throw Error("Update loader disconnected");
      await this.write({id:{text:id},link},image,stage); id = product; name = version; return true;
    }
  }
  const ctx = {
    Updater, productOf, logicalImage, STOCK_FM1, crypto:webcrypto, Uint8Array, isSecureContext:true,
    document:{getElementById:get}, window:{addEventListener(){},confirm:text=>{
      confirmations.push(text);
      if(options.swapAtConfirmation) swap();
      if(options.newerAtConfirmation) name="Mashine 4 MPE 0.10.0";
      return !options.cancel;
    }},
    sessionStorage:{getItem:k=>memory.get(k),setItem:(k,v)=>memory.set(k,v),removeItem:k=>memory.delete(k)},
    navigator:options.unsupported ? {} : {requestMIDIAccess:async()=>access},
    fetch:async()=>({ok:true,arrayBuffer:async()=>options.corrupt ? new ArrayBuffer(2) : Uint8Array.from(bytes).buffer})
  };
  vm.runInNewContext(source, ctx, {filename:"install.js"});
  return {get,log,swap,confirmations,infoQueries:()=>infoQueries,closed:()=>closed,resumable:()=>memory.has(sha),
    disconnect(){ input.state = "disconnected"; connectionListener?.({port:input}); },
    connect:()=>get("connect").click(),async install(){get("backup-check").checked=true;get("backup-check").change();await get("install").click();}};
}

test("release is the pinned FM-1 package and its WebApplication canonical URL agrees", () => {
  assert.equal(sha,"21e5fa79b963dd9a2fb1990c04c092d5316f87825863544d54e0cb3992429aa8");
  assert.equal(bytes.length,610105);
  assert.equal(productOf(bytes),"FM-1_900");
  const json = JSON.parse(html.match(/<script type="application\/ld\+json">([\s\S]*?)<\/script>/)[1]);
  assert.equal(json.url,html.match(/rel="canonical" href="([^"]+)"/)[1]);
  assert.equal(json["@type"],"WebApplication");
  assert.match(html,/id="current">Not checked/);
  assert.match(html,/id="target">Mashine 4 MPE 0.4.3/);
  assert.ok(html.indexOf('id="install-warning"') < html.indexOf('id="install"'));
});

for (const [label, options, expected] of [
  ["stock V16",{id:"FM-1_016"},/M-Flasher/], ["another model",{id:"SMK-37_900"},/M-Flasher/],
  ["unknown stock",{id:"FM-1_017",port:"USB-MIDI"},/recognized stock/],
  ["generic port claiming the shared community number",{id:"FM-1_900",port:"USB Composite Device"},/recognized stock/],
  ["unrelated loader",{id:"ota-FM-1_015"},/already in update mode/], ["multiple devices",{multiple:true},/just one/],
  ["already current",{name:version},/already installed/],
  ["future maintenance release",{name:"Mashine 4 MPE 0.4.10"},/would downgrade/],
  ["future minor release",{name:"Mashine 4 MPE 0.10.0"},/would downgrade/],
  ["future Beatbox",{name:"FELUCCA BEATBOX 1.0"},/would downgrade/],
  ["unversioned Mashine",{name:"Mashine 4 MPE dev"},/could not be verified/],
  ["unknown community family",{name:"FELUCCA CUSTOM 3.0"},/could not be verified/],
  ["unreadable editor name",{name:""},/could not be verified/]
]) test(label + " cannot start a write", async () => {
  const s = simulate(options); await s.connect(); await s.install();
  assert.equal(s.get("install").disabled,true); assert.match(s.get("status").textContent,expected);
  assert.deepEqual(s.log,[]);
});

test("unsupported browser has a readable desktop path", () => {
  const s = simulate({unsupported:true});
  assert.equal(s.get("connect").disabled,true); assert.match(s.get("status").textContent,/M-Flasher/);
});

test("identity check releases the USB MIDI pair for use by M-Flasher", async () => {
  const s = simulate(); await s.connect(); assert.equal(s.closed(),2);
});

for (const [id,port] of [["FM-1_015","SINCO"],["FM-1_016","FM-1"]]) test("stock "+id+" preflight uses identity alone", async()=>{
  const s=simulate({id,port}); await s.connect();
  assert.match(s.get("current").textContent,new RegExp(id));
  assert.match(s.get("status").textContent,/M-Flasher/); assert.equal(s.infoQueries(),0);
  assert.equal(s.get("install").disabled,true); assert.deepEqual(s.log,[]);
});

for(const port of ["FM-1","USB-MIDI","USB Composite Device"]) test("approved normal stock V15 installs through "+port,async()=>{
  const s=simulate({id:"FM-1_015",port});await s.connect();await s.install();
  assert.match(s.confirmations[0],/Stock V15.*\nInstall: Mashine 4 MPE 0.4.3/);
  assert.match(s.confirmations[0],/replaces the factory V15 synth/);
  assert.match(s.confirmations[0],/\.bin and matching \.json/);
  assert.deepEqual(s.log,["ota-FM-1_900"]);assert.match(s.get("status").textContent,/Verified on the FM-1/);
});
test("normal stock V15 confirmation cancellation leaves all firmware alone",async()=>{
  const s=simulate({id:"FM-1_015",port:"USB-MIDI",cancel:true});await s.connect();await s.install();
  assert.match(s.get("status").textContent,/cancelled/);assert.equal(s.infoQueries(),0);assert.deepEqual(s.log,[]);
});
test("stock V15 unexpected loader receives no write",async()=>{
  const s=simulate({id:"FM-1_015",port:"USB Composite Device",foreign:true});await s.connect();await s.install();
  assert.match(s.get("status").textContent,/different update loader/);assert.deepEqual(s.log,[]);
});

test("unplug invalidates the readout and previous backup confirmation",async()=>{
  const s=simulate(); await s.connect(); s.get("backup-check").checked=true; s.disconnect();
  assert.equal(s.get("current").textContent,"Disconnected"); assert.equal(s.get("backup-check").checked,false);
  await s.install(); assert.deepEqual(s.log,[]);
});

test("same-name swapped MIDI ports cannot reuse the earlier identity",async()=>{
  const s=simulate();await s.connect();s.swap();await s.install();
  assert.match(s.get("status").textContent,/changed/);assert.deepEqual(s.log,[]);assert.equal(s.confirmations.length,0);
});

for(const name of ["Mashine 4 MPE 0.4.1","FELUCCA BEATBOX 0.4","FELUCCA CLIPPER 1.3.1FX4"]) test("warn and compare before replacing "+name,async()=>{
  const s=simulate({name}); await s.connect(); assert.equal(s.get("current").textContent,name);
  if(name.includes("CLIPPER")) assert.match(s.get("status").textContent,/Different firmware/);
  await s.install();assert.equal(s.confirmations.length,1);
  assert.ok(s.confirmations[0].includes(name)&&s.confirmations[0].includes(version)&&s.confirmations[0].includes("backup"));
  assert.match(s.get("status").textContent,/Verified on the FM-1/);
});

for (const [label,options,expected,writes] of [
  ["valid update",{},/Verified on the FM-1/,1], ["resume this release",{resume:true},/Verified on the FM-1/,1],
  ["altered package",{corrupt:true},/verification failed/,0], ["cancel",{cancel:true},/cancelled/,0],
  ["unexpected loader at write time",{foreign:true},/different update loader/,0],
  ["same-name swapped port during confirmation",{swapAtConfirmation:true},/changed/,0],
  ["newer firmware after confirmation",{newerAtConfirmation:true},/changed/,0],
  ["reboot into old firmware",{wrongReturn:true},/expected firmware version/,1]
]) test(label, async () => {
  const s=simulate(options); await s.connect();
  assert.equal(s.get("install").disabled,true);
  await s.get("install").click(); assert.deepEqual(s.log,[]);
  await s.install(); assert.match(s.get("status").textContent,expected);
  assert.equal(s.log.length,writes);
  if(options.swapAtConfirmation||options.newerAtConfirmation)assert.equal(s.resumable(),false);
});
