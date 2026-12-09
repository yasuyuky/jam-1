import {connect} from "../emu/usb.mjs";

const byId = id => document.getElementById(id);
const status = byId("status");
let port, selected, decoder, busy = false;

function controls() {
  const connected = port?.input.state === "connected" && port.output.state === "connected";
  byId("device").textContent = connected ? port.output.name : "Disconnected";
  byId("connect").disabled = busy || connected || !navigator.requestMIDIAccess;
  byId("backup").disabled = busy || !connected;
  byId("file").disabled = busy;
  byId("send").disabled = busy || !connected || !selected;
}

async function run(task) {
  if (busy) return;
  busy = true;
  controls();
  try {
    await task();
  } catch (error) {
    status.textContent = error.message;
  } finally {
    busy = false;
    controls();
  }
}

async function setName(bytes) {
  if (!decoder) {
    const {instance} = await WebAssembly.instantiateStreaming(fetch("../emu/jam.wasm"));
    decoder = instance.exports;
    decoder.jam_init();
  }
  if (bytes.length > 9000) throw Error("This file exceeds the JAM-1 set capacity.");
  new Uint8Array(decoder.memory.buffer, decoder.file_ptr(), bytes.length).set(bytes);
  if (!decoder.restore(bytes.length)) throw Error("Invalid or unsupported JAM-1 set.");
  const name = new Uint8Array(decoder.memory.buffer, decoder.set_name(), 25);
  return new TextDecoder().decode(name.subarray(0, name.indexOf(0)));
}

byId("connect").onclick = () => run(async () => {
  status.textContent = "Looking for JAM-1…";
  port = await connect();
  port.input.onstatechange = port.output.onstatechange = controls;
  status.textContent = "Connected to JAM-1.";
});

byId("backup").onclick = () => run(async () => {
  status.textContent = "Reading the device set…";
  const bytes = await port.read();
  const name = await setName(bytes);
  const link = document.createElement("a");
  link.href = URL.createObjectURL(new Blob([bytes], {type: "application/octet-stream"}));
  link.download = (name.toLowerCase().replace(/[^a-z0-9]+/g, "-").replace(/^-|-$/g, "") || "jam-set") + ".jam1";
  link.click();
  setTimeout(() => URL.revokeObjectURL(link.href), 10000);
  status.textContent = "Device set downloaded.";
});

byId("file").onchange = () => run(async () => {
  selected = null;
  const file = byId("file").files[0];
  status.textContent = "";
  if (!file) return;
  if (file.size > 9000) throw Error("This file exceeds the JAM-1 set capacity.");
  const bytes = new Uint8Array(await file.arrayBuffer());
  const name = await setName(bytes);
  selected = bytes;
  status.textContent = `Selected “${name}”.`;
});

byId("send").onclick = () => run(async () => {
  status.textContent = "Sending the set…";
  await port.send(selected);
  status.textContent = "Set saved on the FM-1.";
});

controls();
if (!navigator.requestMIDIAccess)
  status.textContent = "Open this page in desktop Chrome or Edge to use USB MIDI.";
