// SPDX-License-Identifier: GPL-3.0-only
import assert from "node:assert/strict";
import { readFile } from "node:fs/promises";
import test from "node:test";

const html = await readFile(new URL("mashine-set-export.html",import.meta.url),"utf8");
const scripts = [...html.matchAll(/<script(?: [^>]*)?>([\s\S]*?)<\/script>/g)].map(m => m[1]);
assert.equal(scripts.length,2);
new Function(scripts[1]); // The browser UI script must parse too.
const {SetReader,listSlots,exportSlot,fileName} = new Function(scripts[0]+
  "\nreturn {SetReader,listSlots,exportSlot,fileName};")();
const assets = new URL("../assets/beatbox-sets/",import.meta.url);
const fixtures = JSON.parse(await readFile(new URL("index.json",assets),"utf8")).sets;
const first = new Uint8Array(await readFile(new URL(fixtures[0].file,assets)));
const second = new Uint8Array(await readFile(new URL(fixtures[1].file,assets)));
const selected = {index:15,state:1,name:"Lead / set"};

function pack(bytes) {
  const out = [];
  for (let offset=0; offset<bytes.length; offset+=7) {
    const group = Array.from(bytes.slice(offset,offset+7));
    const mask = group.reduce((m,v,i) => m | ((v>>7)<<i),0);
    out.push(mask,...group.map(v => v&127));
  }
  return out;
}

function mock(change = () => {}) {
  const commands = [];
  let handler, reads=0, lists=0;
  const input = {
    async open() {}, async close() {},
    addEventListener(event,callback) { assert.equal(event,"midimessage"); handler=callback; },
    removeEventListener(event,callback) { assert.equal(event,"midimessage"); if (handler===callback) handler=null; }
  };
  const output = {
    async open() {}, async close() {},
    send(frame) {
      assert.deepEqual(frame.slice(0,4),[0xf0,0x7d,0x46,0x4c]);
      assert.equal(frame.at(-1),0xf7);
      const cmd = frame[4], args = frame.slice(5,-1);
      commands.push(cmd);
      const state = {cmd,reads,lists,name:selected.name,bytes:first,respond:true};
      change(state);
      let response=[];
      if (cmd===99) {
        const [start,count] = args;
        assert.deepEqual(args,[start,8]);
        response=[16,start,count];
        for (let i=start; i<start+count; i++)
          response.push(i,i===15 ? 1 : i===3 ? 2 : 0,...(i===15 ? Buffer.from(state.name) : []),0);
        lists++;
      } else {
        assert.equal(cmd,103);
        const [slot,lo,hi,nlo,nhi] = args, off=lo+(hi<<7);
        assert.deepEqual([slot,nlo,nhi],[15,0,2]);
        response=[slot,0,lo,hi,0,2,...pack(state.bytes.slice(off,off+256))];
        reads++;
      }
      if (!state.respond) return;
      if (state.truncate) response.pop();
      queueMicrotask(() => handler?.({data:Uint8Array.from([...frame.slice(0,5),...response,0xf7])}));
    }
  };
  return {reader:new SetReader(input,output),commands};
}

test("exports an occupied slot byte-for-byte using the two read-only commands",async () => {
  const {reader,commands}=mock();
  await reader.open();
  try {
    const slots=await listSlots(reader);
    assert.equal(slots.length,16);
    assert.equal(slots[3].state,2);
    assert.deepEqual(slots[15],selected);
    const result=await exportSlot(reader,selected,()=>{});
    assert.deepEqual(result,first);
    assert.equal(fileName(selected),"U16 - Lead - set.bin");
    assert.equal(commands.filter(c=>c===103).length,30);
    assert.equal(commands.filter(c=>c===99).length,6);
    assert.throws(()=>reader.request(101,[]),/Unsupported command/);
  } finally { await reader.close(); }
});

for (const [title,change,message] of [
  ["rejects a valid but different second read",s=>{ if (s.reads>=15) s.bytes=second; },/changed during export/],
  ["rejects a renamed slot",s=>{ if (s.lists>=2) s.name="Other"; },/selected slot changed/],
  ["rejects a failed native checksum",s=>{ s.bytes=first.slice(); s.bytes[100]^=1; },/checksum failed/],
  ["rejects a foreign project magic",s=>{ s.bytes=first.slice(); s.bytes[0]=0; },/header or size/],
  ["rejects malformed data lengths",s=>{ s.truncate=s.cmd===103; },/Unexpected project chunk/]
]) test(title,async () => {
  const {reader}=mock(change);
  await reader.open();
  try { await assert.rejects(exportSlot(reader,selected,()=>{}),message); }
  finally { await reader.close(); }
});

test("disconnect rejects an outstanding request without sending another command",async () => {
  const {reader,commands}=mock(s=>{ s.respond=false; });
  await reader.open();
  const result=assert.rejects(listSlots(reader),/connection closed/);
  await reader.close();
  await result;
  assert.deepEqual(commands,[99]);
});
