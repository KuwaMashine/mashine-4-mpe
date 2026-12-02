// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Kuwa Mashine
import { Updater } from "./fm1ota.js";
import { logicalImage, productOf } from "./fm1pkg.js";

const file = "mashine-4-mpe-0.4.3.fwsc";
const sha = "21e5fa79b963dd9a2fb1990c04c092d5316f87825863544d54e0cb3992429aa8";
const size = 610105;
const product = "FM-1_900";
const version = "Mashine 4 MPE 0.4.3";
const loader = "ota-" + product;
const infoHeader = [0xf0, 0x7d, 0x46, 0x4c, 1];
const $ = id => document.getElementById(id);
const say = text => { if ($("status").textContent !== text) $("status").textContent = text; };
let access, device, busy = false, writing = false;
const openedPorts = new Set();
let attempt;
try { attempt = Number(sessionStorage.getItem(sha)); } catch {}

function remember(time) {
  attempt = time;
  try { if (time) sessionStorage.setItem(sha, String(time)); else sessionStorage.removeItem(sha); } catch {}
}
function recentlyStarted() { return attempt > 0 && Date.now() - attempt < 60 * 60 * 1000; }
function refresh() {
  $("connect").disabled = busy || !navigator.requestMIDIAccess || !isSecureContext;
  $("install").disabled = busy || !device || !$("backup-check").checked;
  $("backup-check").disabled = busy;
  $("install").textContent = device?.resume ? "Resume Mashine 0.4.3" : "Install Mashine 0.4.3";
  $("progress").hidden = !writing;
}
function portKey(port) {
  return (port.name || "").toLowerCase().replace(/^midi(?:in|out)\d*\s*\((.*)\)$/, "$1").trim();
}
function candidates(ports) {
  return [...ports.values()].filter(p => p.state !== "disconnected" &&
    /\b(fm-1|clipper|felucca|sloop|mashine)\b/i.test(p.name || ""));
}
async function releasePorts() {
  const ports = [...openedPorts];
  openedPorts.clear();
  await Promise.allSettled(ports.filter(p => typeof p.close === "function").map(p => p.close()));
}

// Keep the upstream transfer protocol, while binding every handshake to one named FM-1 pair.
class MashineUpdater extends Updater {
  async find(filter) {
    const inputs = candidates(this.access.inputs), outputs = candidates(this.access.outputs);
    if (!inputs.length || !outputs.length) return null;
    if (inputs.length !== 1 || outputs.length !== 1 || portKey(inputs[0]) !== portKey(outputs[0]))
      throw new Error("Connect just one FM-1 by USB, then check it again.");
    openedPorts.add(inputs[0]); openedPorts.add(outputs[0]);
    const pair = new Updater({ inputs, outputs });
    return pair.find(filter);
  }
  async write(ota, image, step) {
    if (ota.id.text !== loader) {
      ota.link.close();
      throw new Error("A different update loader answered. Finish that update with its own updater.");
    }
    return super.write(ota, image, step);
  }
}

async function firmwareName(link) {
  link.drain();
  if (!link.send([...infoHeader, 0xf7])) return "";
  const until = Date.now() + 1600;
  while (Date.now() < until) {
    const p = await link.read(Math.max(1, until - Date.now()));
    if (!p) break;
    if (!infoHeader.every((b,i) => p[i] === b) || p[p.length - 1] !== 0xf7) continue;
    const end = p.indexOf(0, infoHeader.length);
    if (end < 6 || end > 29 || !p.slice(5,end).every(c => c >= 32 && c < 127)) continue;
    return String.fromCharCode(...p.slice(5,end));
  }
  return "";
}
async function identify(up) {
  const d = await up.find();
  if (!d) throw new Error("No compatible FM-1 replied. Check the USB cable and close other MIDI apps. For stock firmware use M-Flasher below.");
  try {
    const id = d.id.text;
    if (id === loader && recentlyStarted()) return { id, name: "Mashine update loader", port: d.name, resume: true };
    if (id.startsWith("ota-")) throw new Error("The instrument is already in update mode. Finish the existing update with its original updater, or use M-Flasher.");
    if (!/^FM-1_9\d\d$/.test(id)) throw new Error("Device reported " + id + ". For stock or unrecognized firmware use M-Flasher below.");
    const name = await firmwareName(d.link);
    if (!/^(FELUCCA(?:\s|$)|Mashine 4 MPE\s|(?:LinnStrument\s+)?Beatbox\s|Clipper\s|SLOOP\s)/i.test(name))
      throw new Error("This FM-1 did not identify a supported running firmware. Use M-Flasher below.");
    return { id, name, port: d.name, resume: false };
  } finally { d.link.close(); }
}
async function verifiedImage() {
  const r = await fetch("./" + file, {cache:"no-store",credentials:"same-origin",redirect:"error"});
  if (!r.ok) throw new Error("Firmware download failed. Check your connection or download the release for M-Flasher.");
  const bytes = new Uint8Array(await r.arrayBuffer());
  const digest = [...new Uint8Array(await crypto.subtle.digest("SHA-256", bytes))].map(n => n.toString(16).padStart(2,"0")).join("");
  if (digest !== sha || bytes.length !== size || productOf(bytes) !== product)
    throw new Error("Firmware verification failed. No update was started. Reload the page or download the release again.");
  return logicalImage(bytes);
}
$("connect").addEventListener("click",async () => {
  if (busy) return;
  busy = true; device = null; $("port").textContent = ""; refresh();
  try {
    say("Waiting for MIDI permission and the FM-1 identity…");
    access = await navigator.requestMIDIAccess({sysex:true});
    const found = await identify(new MashineUpdater(access));
    $("port").textContent = found.port + " · " + found.name;
    if (found.name === version) { remember(0); say(version + " is already installed. Your instrument is ready."); }
    else { device = found; say(found.resume ? "The interrupted update for this release can be resumed after backup confirmation." :
      "FM-1 identified. Confirm your full backup, then select Install when you are ready."); }
  } catch (e) { say(e.name === "NotAllowedError" || e.name === "SecurityError" ? "MIDI SysEx access was denied. Allow it in site settings or use M-Flasher below." : e.message); }
  finally { await releasePorts(); busy = false; refresh(); }
});
$("backup-check").addEventListener("change",refresh);
$("install").addEventListener("click",async () => {
  if (busy || !device || !$("backup-check").checked) return;
  const original = device;
  busy = true; refresh();
  try {
    say("Checking the release file and connected FM-1…");
    const image = await verifiedImage(), up = new MashineUpdater(access);
    const now = await identify(up);
    if (now.id !== original.id || now.port !== original.port || now.name !== original.name || now.resume !== original.resume)
      throw new Error("The connected firmware or port changed. Check the FM-1 again.");
    if (!window.confirm("Install Mashine 4 MPE 0.4.3 on " + now.port + " (" + now.name + ")? Keep USB and power connected until it restarts.")) {
      say("Installation cancelled. No update was started."); return;
    }
    writing = true; refresh();
    const stages = {start:"Starting the verified update…", verify:"FM-1 is checking the package…", loader:"Waiting for the Mashine update loader…",
      write:"Writing firmware. Keep power and USB connected.", reboot:"Restarting and reconnecting to the FM-1…", done:"Checking the firmware version…"};
    const step = (key,detail) => {
      if (key === "start" && detail !== now.id) throw new Error("The FM-1 identity changed. Check the instrument again.");
      if (stages[key]) say(stages[key]);
    };
    remember(Date.now());
    if (now.resume) {
      if (!await up.resume(image, step, {product})) throw new Error("The interrupted write did not finish. Keep power connected and check the instrument again.");
    } else await up.install(image, product, step);
    const returned = await identify(up);
    if (returned.name !== version || returned.id !== product) throw new Error("Write finished; the expected firmware version was not confirmed. Check the FM-1 startup screen.");
    remember(0); $("port").textContent = returned.port + " · " + returned.name;
    say("Verified on the FM-1: " + version + ". Press HOME to open PLAYER.");
    device = null;
  } catch (e) {
    device = null;
    const errors = {lost:"USB disconnected during the update. Reconnect the same FM-1 and check it again.",
      noloader:"The update loader did not appear. Reconnect the same FM-1 and check it again.",
      noreturn:"The firmware write finished but the FM-1 did not reconnect. Check the screen and read its identity again.",
      stopped:"The transfer stopped. Keep power connected and check the FM-1 again.",
      mismatch:"The restarted device reported a different package identity. Verify the startup screen before retrying."};
    say(errors[e.code] || e.message);
  } finally { await releasePorts(); writing = false; busy = false; refresh(); }
});
window.addEventListener("beforeunload", e => { if (writing) { e.preventDefault(); e.returnValue = ""; } });
if (!isSecureContext || !navigator.requestMIDIAccess)
  say("Web MIDI SysEx is unavailable here. Open this page over HTTPS in desktop Chrome or Edge, or use the M-Flasher instructions below.");
refresh();
