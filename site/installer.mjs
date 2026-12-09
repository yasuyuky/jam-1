import {logicalImage, productOf} from "./fm1pkg.js";
import {hasFeluccaLoader, Updater} from "./fm1ota.js";

const button = document.querySelector("#install");
const product = button.dataset.product;
const status = document.querySelector("#status");
const progress = document.querySelector("#progress");
let image;

async function prepare() {
  if (!navigator.requestMIDIAccess) {
    status.textContent = "Open this page in desktop Chrome or Edge to install over USB MIDI.";
    return;
  }
  const response = await fetch(document.querySelector("#package").href, {cache: "no-cache"});
  if (!response.ok) throw Error("Could not download the firmware. Reload to try again.");
  const raw = new Uint8Array(await response.arrayBuffer());
  const hash = new Uint8Array(await crypto.subtle.digest("SHA-256", raw));
  const hex = Array.from(hash, b => b.toString(16).padStart(2, "0")).join("");
  if (hex !== button.dataset.sha256 || productOf(raw) !== product || !hasFeluccaLoader(raw))
    throw Error("Firmware verification failed. Reload to fetch a fresh copy.");
  image = logicalImage(raw);
  button.disabled = false;
  status.textContent = "Ready to install.";
}

function step(phase, value) {
  const messages = {
    start: "FM-1 connected.", verify: "The FM-1 is checking the package.",
    loader: "Waiting for update mode…", resume: "Resuming the transfer…",
    reboot: "Waiting for the FM-1 to restart…", done: "JAM-1 is installed."
  };
  if (phase === "write") {
    progress.value = value;
    status.textContent = `Writing firmware · ${value}%`;
  } else if (phase === "stall") {
    status.textContent = `Waiting for the FM-1 · ${value}s`;
  } else {
    progress.removeAttribute("value");
    status.textContent = messages[phase];
  }
}

function keepPageOpen(event) {
  event.preventDefault();
  event.returnValue = "";
}

button.addEventListener("click", async () => {
  button.disabled = true;
  progress.hidden = false;
  progress.removeAttribute("value");
  status.textContent = "Connecting to the FM-1…";
  try {
    const midi = await navigator.requestMIDIAccess({sysex: true});
    const updater = new Updater(midi);
    window.addEventListener("beforeunload", keepPageOpen);
    const loader = await updater.find(id => /^ota-/i.test(id.model));
    if (loader) {
      if (loader.id.model.toLowerCase() !== "ota-fm-1") {
        loader.link.close();
        throw Error("The connected update loader belongs to another instrument.");
      }
      await updater.write(loader, image, step, product);
      step("reboot");
      const device = await updater.waitFor(id => id.text === product, updater.T.waitReboot);
      if (!device) throw Error("Firmware written. Check that the FM-1 restarts into JAM-1.");
      device.link.close();
    } else {
      await updater.install(image, product, step);
    }
    step("done");
    progress.value = 100;
  } catch (error) {
    progress.hidden = true;
    status.textContent = error.name === "NotAllowedError"
      ? "MIDI access was denied. Allow MIDI SysEx for this site and try again."
      : error.message;
  } finally {
    window.removeEventListener("beforeunload", keepPageOpen);
    button.disabled = false;
  }
});

prepare().catch(error => { status.textContent = error.message; });
