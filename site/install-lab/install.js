// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Kuwa Mashine
import { Updater } from "../install/fm1ota.js";
import { logicalImage, productOf, STOCK_FM1 } from "../install/fm1pkg.js";

const file = "mashine-4-mpe-0.5.5-lab.fwsc";
const sha = "0276a42e4fdd4280370e2f07470eaf220cc8336b08e1d0a03c5f1fa3f5a1ac9e";
const size = 610105;
const product = "FM-1_900";
const version = "Mashine 4 MPE 0.5.5-lab";
const targetParts = version.split(" ").at(-1).replace(/-lab$/, "").split(".").map(Number);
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
  $("install").disabled = busy || !device?.canInstall || !$("backup-check").checked;
  $("backup-check").disabled = busy;
  $("install").textContent = device?.resume ? "Resume Mashine 0.5.5-lab" : "Install Mashine 0.5.5-lab";
  $("progress").hidden = !writing;
}
function portKey(port) {
  return (port.name || "").toLowerCase().replace(/^midi(?:in|out)\d*\s*\((.*)\)$/, "$1").trim();
}
function genericStockPort(port) {
  return /^(?:usb-midi|usb composite)(?: device)?(?: \d+)?$/.test(portKey(port));
}
function candidates(ports) {
  return [...ports.values()].filter(p => p.state !== "disconnected" &&
    (genericStockPort(p) || /\b(fm-1|clipper|felucca|sloop|mashine|sinco|kayo)\b/i.test(p.name || "")));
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
    const found = await pair.find(filter);
    if (!found) return null;
    found.input = inputs[0]; found.output = outputs[0];
    // Check the same open link the updater is about to use, after the confirmation dialog.
    if (this.confirmed) {
      const expected = this.confirmed;
      this.confirmed = null;
      try { checkSame(await describe(found), expected); }
      catch (e) { found.link.close(); throw e; }
    }
    return found;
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
async function describe(d) {
  const id = d.id.text;
  const result = {id, port:d.name, input:d.input, output:d.output, name:id, canInstall:false, resume:false};
  const stock = STOCK_FM1.find(entry => entry.product === id);
  if (stock) {
    result.name = "Stock " + stock.version + " (reported " + id + ")";
    result.canInstall = stock.version === "V15";
    result.message = result.canInstall ?
      "Installing Mashine replaces the factory V15 synth and can make its sounds inaccessible. Verify your full M-Flasher backup before continuing." :
      "Stock " + stock.version + " is detected. This browser installer supports factory V15. Use M-Flasher below for this version.";
    return result;
  }
  if (genericStockPort(d.input)) {
    result.name = id + " · version unverified";
    result.message = "This generic USB MIDI port did not report a recognized stock FM-1. Check the instrument and use M-Flasher if needed.";
    return result;
  }
  if (id.startsWith("ota-")) {
    result.resume = result.canInstall = id === loader && recentlyStarted();
    result.name = "Update loader " + id + " · running version unavailable";
    result.message = result.resume ? "Resume the interrupted 0.5.5-lab update on this same FM-1 after confirming your backup." :
      "The instrument is already in update mode. Finish its original update or use M-Flasher.";
    return result;
  }
  if (!/^FM-1_9\d\d$/.test(id)) {
    result.name = id + " · version unverified";
    result.message = "Unsupported device or firmware identity. Confirm the model and version before using M-Flasher.";
    return result;
  }
  const name = await firmwareName(d.link);
  result.name = name || "Version unreadable (reported " + id + ")";
  const own = /^(?:Mashine 4 MPE|(?:FELUCCA\s+)?(?:LinnStrument\s+)?Beatbox)\s+v?(\d{1,6}\.\d{1,6}(?:\.\d{1,6})?)(?:-lab)?$/i.exec(name);
  if (own) {
    const parts = own[1].split(".").map(Number);
    const delta = targetParts.map((n,i)=>(parts[i] ?? 0)-n).find(n=>n!==0) ?? 0;
    result.canInstall = delta < 0;
    result.message = delta < 0 ? "An older release is installed. Confirm your backup before updating." :
      delta === 0 ? "Version 0.5.5-lab is already installed. Your instrument is ready." :
      "Your instrument has a newer release. Installing 0.5.5-lab would downgrade it. Keep the installed version.";
  } else if (/^(?:FELUCCA(?:\s+(?:CLIPPER|SLOOP))?|CLIPPER|SLOOP)\s+v?\d+(?:\.\d+){0,3}(?:FX\d+|[ -][\w. -]+)?$/i.test(name)) {
    result.canInstall = true;
    result.message = "Different firmware is installed. Continuing replaces " + name + " with " + version + ". Confirm your backup first.";
  } else {
    result.message = "The current firmware version could not be verified. Check the FM-1 startup or About screen and use M-Flasher if needed.";
  }
  return result;
}
async function identify(up) {
  const d = await up.find();
  if (!d) throw new Error("No FM-1 identity was readable. Check the USB cable, close other MIDI apps and check again. For stock firmware use M-Flasher below.");
  try { return await describe(d); } finally { d.link.close(); }
}
function checkSame(now, original) {
  if (!now.canInstall || now.id !== original.id || now.input !== original.input || now.output !== original.output ||
      now.name !== original.name || now.resume !== original.resume)
    throw new Error("The connected firmware or MIDI port changed. Check the FM-1 and confirm its backup again.");
}
function deviceChanged(event) {
  if (!device || busy || event.port.state !== "disconnected" || (event.port !== device.input && event.port !== device.output)) return;
  device = null; $("backup-check").checked = false; $("port").textContent = "";
  $("current").textContent = "Disconnected";
  say("FM-1 disconnected. Reconnect it and check the current firmware again."); refresh();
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
  busy = true; device = null; $("port").textContent = ""; $("current").textContent = "Checking…"; $("backup-check").checked = false; refresh();
  try {
    say("Waiting for MIDI permission and the FM-1 identity…");
    access?.removeEventListener?.("statechange",deviceChanged);
    access = await navigator.requestMIDIAccess({sysex:true});
    access.addEventListener?.("statechange",deviceChanged);
    const found = await identify(new MashineUpdater(access));
    $("port").textContent = found.port; $("current").textContent = found.name;
    if (found.name === version) remember(0);
    if (found.canInstall) device = found;
    say(found.message);
  } catch (e) { $("current").textContent = "Version unreadable"; say(e.name === "NotAllowedError" || e.name === "SecurityError" ? "MIDI SysEx access was denied. Allow it in site settings or use M-Flasher below." : e.message); }
  finally { await releasePorts(); busy = false; refresh(); }
});
$("backup-check").addEventListener("change",refresh);
$("install").addEventListener("click",async () => {
  if (busy || !device?.canInstall || !$("backup-check").checked) return;
  const original = device;
  busy = true; refresh();
  try {
    say("Checking the release file and connected FM-1…");
    const image = await verifiedImage(), up = new MashineUpdater(access);
    const now = await identify(up);
    checkSame(now, original);
    const warning = now.id === "FM-1_015" ? "This replaces the factory V15 synth. Its original sounds and patches may become inaccessible." : "Saved sounds and sets may become inaccessible.";
    if (!window.confirm("Current: " + now.name + "\nInstall: " + version + "\n\nThis writes firmware to " + now.port + ". " + warning + " Continue with your full .bin and matching .json backup saved and USB power connected?")) {
      say("Installation cancelled. No update was started."); return;
    }
    writing = true; refresh();
    const stages = {start:"Starting the verified update…", verify:"FM-1 is checking the package…", loader:"Waiting for the Mashine update loader…",
      write:"Writing firmware. Keep power and USB connected.", reboot:"Restarting and reconnecting to the FM-1…", done:"Checking the firmware version…"};
    const step = (key,detail) => {
      if (key === "start") {
        if (detail !== now.id) throw new Error("The FM-1 identity changed. Check the instrument again.");
        remember(Date.now());
      }
      if (stages[key]) say(stages[key]);
    };
    up.confirmed = now;
    if (now.resume) {
      if (!await up.resume(image, step, {product})) throw new Error("The interrupted write did not finish. Keep power connected and check the instrument again.");
    } else await up.install(image, product, step);
    const returned = await identify(up);
    if (returned.name !== version || returned.id !== product) throw new Error("Write finished; the expected firmware version was not confirmed. Check the FM-1 startup screen.");
    remember(0); $("port").textContent = returned.port; $("current").textContent = returned.name;
    say("Verified on the FM-1: " + version + ". Press HOME to open PLAYER.");
    device = null;
  } catch (e) {
    device = null; $("backup-check").checked = false; $("current").textContent = "Check again";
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
