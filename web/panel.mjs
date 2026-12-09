const byId = id => document.getElementById(id);
const buttonNames = ["FX","SEL","ENV","LFO","EDIT","GLO","HOME","SAVE","ARP","SEQ","PLAY","REC","OCT−","OCT+"];
const dialNames = ["SELECT","ALGORITHM","PRESETS","K1","K2","K3","K4","MASTER"];
const white = [0,2,4,6,7,9,11,12,14,16,18,19,21,23,24,26];
const black = [1,3,5,8,10,13,15,17,20,22,25];
const pitches = ["C","C♯","D","E♭","E","F","F♯","G","A♭","A","B♭","B"];
const EDIT = 4;

export function frontPanel(send) {
  const face = byId("fm1"), buttons = [], keys = [], held = new Map();
  const lcd = byId("lcd"), context = lcd.getContext("2d"), image = context.createImageData(240,240);
  const dialog = byId("lcd-dialog"), large = byId("large-lcd").getContext("2d");
  let keyFocus = 0, lastButtons = 0, lastKeys = 0;

  function publish() {
    let buttonMask = 0, keyMask = 0;
    for (const {type, index, edit} of held.values()) {
      if (type === "key") keyMask |= 1 << index;
      else buttonMask |= 1 << index;
      if (edit) buttonMask |= 1 << EDIT;
    }
    if (buttonMask === lastButtons && keyMask === lastKeys) return;
    lastButtons = buttonMask;
    lastKeys = keyMask;
    for (const [controls, mask] of [[buttons,buttonMask],[keys,keyMask]])
      controls.forEach((control,i) => control.classList.toggle("pressed", !!(mask & (1 << i))));
    send("panelInput", buttonMask, keyMask);
  }

  function press(source, type, index, edit = false) {
    held.set(source, {type, index, edit});
    publish();
  }
  function release(source) { if (held.delete(source)) publish(); }
  function focusKey(index, scroll = true) {
    keys[keyFocus].tabIndex = -1;
    keyFocus = index;
    keys[index].tabIndex = 0;
    keys[index].focus({preventScroll:true});
    if (scroll) keys[index].scrollIntoView({block:"nearest",inline:"nearest"});
  }
  function control(parent, type, index, label) {
    const b = document.createElement("button");
    b.type = "button";
    b.dataset[type] = index;
    b.setAttribute("aria-label", label);
    (type === "key" ? keys : buttons)[index] = b;
    parent.append(b);
    b.onpointerdown = event => {
      if (event.button !== 0 || b.matches(":disabled")) return;
      if (type === "key") focusKey(index,false);
      b.setPointerCapture(event.pointerId);
      press(event.pointerId, type, index, event.shiftKey);
    };
    b.onpointerup = b.onpointercancel = b.onlostpointercapture = e => release(e.pointerId);
    // Assistive technology can activate a button without sending pointer or keyboard events.
    b.onclick = e => {
      if (e.detail === 0 && !b.matches(":disabled")) { press("click",type,index,e.shiftKey); release("click"); }
    };
    return b;
  }

  function dial(parent, index) {
    const b = document.createElement("button"), name = dialNames[index];
    b.type = "button";
    b.className = "dial";
    b.innerHTML = '<span class="cap" aria-hidden="true"></span><span class="legend"></span>';
    b.lastChild.textContent = name;
    b.setAttribute("aria-label", name + " knob");
    b.dataset.dial = index;
    b.title = name + " · Drag vertically, scroll or use the arrow keys";
    // SELECT and PRESETS have no performance assignment in JAM-1.
    b.disabled = index === 0 || index === 2;
    if (b.disabled) b.title = name + " · Unassigned in JAM-1";
    let position = index === 7 ? 32 : 0;
    const indicate = () => b.style.setProperty("--angle", (index === 7 ? -135+position*270/32 : position*12) + "deg");
    function turn(delta) {
      if (index === 7) delta = Math.max(0,Math.min(32,position+delta)) - position;
      if (!delta) return;
      position += delta;
      indicate();
      send("panelTurn",index,delta);
    }
    indicate();
    b.onpointerdown = e => {
      if (e.button !== 0 || b.matches(":disabled")) return;
      b.setPointerCapture(e.pointerId);
      let y = e.clientY;
      b.onpointermove = move => {
        if (move.pointerId !== e.pointerId) return;
        const steps = Math.trunc((y-move.clientY)/5);
        if (steps) { y -= steps*5; turn(steps); }
      };
    };
    b.onlostpointercapture = () => { b.onpointermove = null; };
    b.addEventListener("wheel", e => {
      if (b.matches(":disabled") || e.ctrlKey || !e.deltaY) return;
      e.preventDefault();
      turn(Math.sign(-e.deltaY));
    }, {passive:false});
    b.onkeydown = e => {
      const delta = {ArrowLeft:-1,ArrowDown:-1,ArrowRight:1,ArrowUp:1,PageDown:-8,PageUp:8}[e.key];
      if (delta) { e.preventDefault(); e.stopPropagation(); turn(delta); }
    };
    parent.append(b);
  }

  for (const index of [7,0,2,1]) dial(byId("system-dials"),index);
  for (const index of [3,4,5,6]) dial(byId("part-dials"),index);
  buttonNames.forEach((name, index) => {
    const b = control(byId(index < 12 ? "panel-buttons" : "octaves"), "button", index, name);
    b.className = "switch";
    b.textContent = name;
    b.disabled = index === 0 || index >= 12;
    if (b.disabled) b.title = name + " · Unassigned in JAM-1";
  });
  for (let i=0; i<27; i++) {
    const midi = 53+i, note = pitches[midi%12] + (Math.floor(midi/12)-1);
    const b = control(byId("keybed"), "key", i, note + " key");
    const isWhite = white.includes(i);
    b.className = "touch-key " + (isWhite ? "natural" : "sharp");
    b.style.setProperty("--slot", isWhite ? white.indexOf(i)+.5 : white.indexOf(i-1)+1);
    b.title = note;
    b.tabIndex = i === 0 ? 0 : -1;
  }

  face.addEventListener("keydown", e => {
    if (e.ctrlKey || e.metaKey || e.altKey || byId("instrument").disabled) return;
    const b = e.target.closest("button");
    if (b?.dataset.key !== undefined && ["ArrowLeft","ArrowRight","Home","End"].includes(e.key)) {
      e.preventDefault();
      const to = {ArrowLeft:keyFocus-1,ArrowRight:keyFocus+1,Home:0,End:26}[e.key];
      focusKey(Math.max(0, Math.min(26,to)));
      return;
    }
    let type = "button", index;
    if (e.key === "Shift") index = EDIT;
    else if (b?.dataset.dial !== undefined && (e.key === " " || e.key === "Enter")) return;
    else if (b && (e.key === " " || e.key === "Enter")) {
      type = b.dataset.key === undefined ? "button" : "key";
      index = Number(b.dataset[type]);
    } else if (e.code === "Space" || e.code === "Enter") index = e.code === "Space" ? 10 : 11;
    else {
      const letter = "qwertyuiasdfghjk".indexOf(e.key.toLowerCase());
      const digit = "1234567890-".indexOf(e.key);
      if (letter < 0 && digit < 0) return;
      type = "key"; index = letter >= 0 ? white[letter] : black[digit];
    }
    e.preventDefault();
    if (!e.repeat) press(e.code,type,index,e.shiftKey);
  });
  window.addEventListener("keyup", e => release(e.code));
  function releaseAll() { held.clear(); publish(); }
  window.addEventListener("blur",releaseAll);
  document.addEventListener("visibilitychange", () => { if (document.hidden) releaseAll(); });

  byId("enlarge").onclick = () => { large.drawImage(lcd,0,0); dialog.showModal(); };
  byId("lcd-close").onclick = () => dialog.close();
  function display(panel, state) {
    const pixels = panel.pixels;
    if (pixels) {
      for (let src=0, dst=0; src<pixels.length; src+=2, dst+=4) {
        const value = (pixels[src]<<8) | pixels[src+1];
        image.data[dst] = (value>>11)*255/31;
        image.data[dst+1] = ((value>>5)&63)*255/63;
        image.data[dst+2] = (value&31)*255/31;
        image.data[dst+3] = 255;
      }
      context.putImageData(image,0,0);
      if (dialog.open) large.drawImage(lcd,0,0);
    }
    for (const [controls, mask] of [[buttons,panel.buttons],[keys,panel.keys]])
      controls.forEach((control,i) => control.classList.toggle("lit", !!(mask & (1 << i))));
    const source = {"-1":"Live",0:"Take A",1:"Take B",2:"Set"}[state[3]];
    const caption = [panel.title,source,state[0] ? "Playing" : "Stopped",panel.message].filter(Boolean).join(" · ");
    const status = byId("panel-status");
    if (status.textContent !== caption) status.textContent = caption;
  }
  return display;
}
