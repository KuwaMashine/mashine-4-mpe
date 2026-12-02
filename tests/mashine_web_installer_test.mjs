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
const { productOf, logicalImage } = await import("data:text/javascript;base64," + packageModule);
const version = "Mashine 4 MPE 0.4.3";

function simulate(options = {}) {
  const elements = new Map();
  function get(id) {
    if (!elements.has(id)) elements.set(id, { textContent:"", addEventListener(event,fn) { this[event] = fn; } });
    return elements.get(id);
  }
  const memory = new Map(options.resume ? [[sha,String(Date.now())]] : []);
  const log = [];
  let closed = 0;
  const input = {name:"Clipper",state:"connected",close:async()=>{closed++;}}, output = {...input};
  const access = {inputs:[input],outputs:[output]};
  if (options.multiple) access.inputs.push({...input});
  let id = options.id || (options.resume ? "ota-FM-1_900" : "FM-1_900");
  let name = options.name || "FELUCCA BEATBOX 0.4.2";
  const link = {close(){},drain(){},send(data) {
    assert.deepEqual(Array.from(data),[240,125,70,76,1,247]);
    return true;
  },async read() { return [240,125,70,76,1,...Buffer.from(name,"ascii"),0,247]; }};
  class Updater {
    constructor(ports){ this.access = ports; }
    async find(filter){
      const identity = {text:id,model:id.split("_")[0]};
      return filter && !filter(identity) ? null : {id:identity,name:input.name,link};
    }
    async write(ota) { log.push(ota.id.text); return {finished:true}; }
    async install(image, product, stage) {
      assert.equal(image.length,bytes.length - 20);
      stage("start",id);
      await this.write({id:{text:options.foreign ? "ota-FM-1_015" : "ota-FM-1_900"},link},image,stage);
      id = product; name = options.wrongReturn ? "FELUCCA BEATBOX 0.4.2" : version;
    }
    async resume(image,stage,{product}) {
      await this.write({id:{text:id},link},image,stage); id = product; name = version; return true;
    }
  }
  const ctx = {
    Updater, productOf, logicalImage, crypto:webcrypto, Uint8Array, isSecureContext:true,
    document:{getElementById:get}, window:{addEventListener(){},confirm:()=>!options.cancel},
    sessionStorage:{getItem:k=>memory.get(k),setItem:(k,v)=>memory.set(k,v),removeItem:k=>memory.delete(k)},
    navigator:options.unsupported ? {} : {requestMIDIAccess:async()=>access},
    fetch:async()=>({ok:true,arrayBuffer:async()=>options.corrupt ? new ArrayBuffer(2) : Uint8Array.from(bytes).buffer})
  };
  vm.runInNewContext(source, ctx, {filename:"install.js"});
  return {get,log,closed:()=>closed,connect:()=>get("connect").click(),async install(){get("backup-check").checked=true;get("backup-check").change();await get("install").click();}};
}

test("release is the pinned FM-1 package and its WebApplication canonical URL agrees", () => {
  assert.equal(sha,"21e5fa79b963dd9a2fb1990c04c092d5316f87825863544d54e0cb3992429aa8");
  assert.equal(bytes.length,610105);
  assert.equal(productOf(bytes),"FM-1_900");
  const json = JSON.parse(html.match(/<script type="application\/ld\+json">([\s\S]*?)<\/script>/)[1]);
  assert.equal(json.url,html.match(/rel="canonical" href="([^"]+)"/)[1]);
  assert.equal(json["@type"],"WebApplication");
});

for (const [label, options, expected] of [
  ["stock firmware",{id:"FM-1_015"},/M-Flasher/], ["another model",{id:"SMK-37_900"},/M-Flasher/],
  ["unrelated loader",{id:"ota-FM-1_015"},/already in update mode/], ["multiple devices",{multiple:true},/just one/],
  ["already current",{name:version},/already installed/]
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

for (const [label,options,expected,writes] of [
  ["valid update",{},/Verified on the FM-1/,1], ["resume this release",{resume:true},/Verified on the FM-1/,1],
  ["altered package",{corrupt:true},/verification failed/,0], ["cancel",{cancel:true},/cancelled/,0],
  ["unexpected loader at write time",{foreign:true},/different update loader/,0],
  ["reboot into old firmware",{wrongReturn:true},/expected firmware version/,1]
]) test(label, async () => {
  const s=simulate(options); await s.connect();
  assert.equal(s.get("install").disabled,true);
  await s.get("install").click(); assert.deepEqual(s.log,[]);
  await s.install(); assert.match(s.get("status").textContent,expected);
  assert.equal(s.log.length,writes);
});
