/* ---------- aperçus animés (inspirés des simulateurs d'esp-labs, en canvas) ---------- */
const PV = { live: [] };
const C = { paper: "#0c121c", grid: "#1e2e42", trace: "#5ae6be", ink: "#e6ecf5", muted: "#788ca5", amber: "#ffb03c", coral: "#ff6054", blue: "#5aa0ff", violet: "#b082ff", pink: "#ff80c8", pcb: "#14201c", edge: "#2a3a34", pad: "#d4a24a", rc: "#1f56a8" };
const reduceMotion = () => matchMedia("(prefers-reduced-motion: reduce)").matches;

function stopPreviews() { PV.live.forEach(s => s()); PV.live = []; }

// Monte un canvas de w×h (coordonnées logiques) ; draw(ctx, t, dt) est rappelé à chaque image tant que visible.
function pvStage(host, w, h, draw) {
  const cv = document.createElement("canvas");
  cv.className = "pv__cv"; cv.style.aspectRatio = `${w} / ${h}`;
  const dpr = Math.min(window.devicePixelRatio || 1, 2);
  cv.width = Math.round(w * dpr); cv.height = Math.round(h * dpr);
  const ctx = cv.getContext("2d"); ctx.scale(dpr, dpr);
  host.append(cv);
  let raf = 0, last = 0, t0 = 0, visible = true, dead = false, paused = false;
  const frame = ts => {
    if (dead) return;
    raf = 0;
    if (!t0) t0 = ts;
    const t = (ts - t0) / 1000, dt = Math.min(0.1, (ts - last) / 1000 || 0.016); last = ts;
    ctx.clearRect(0, 0, w, h);
    draw(ctx, t, dt);
    if (visible && !document.hidden && !paused && !reduceMotion()) raf = requestAnimationFrame(frame);
  };
  const kick = () => { if (!raf && !dead) raf = requestAnimationFrame(frame); };
  const io = new IntersectionObserver(es => { visible = es[0].isIntersecting; if (visible) kick(); });
  io.observe(cv);
  const onVis = () => kick();
  document.addEventListener("visibilitychange", onVis);
  kick();
  const stop = () => { dead = true; cancelAnimationFrame(raf); io.disconnect(); document.removeEventListener("visibilitychange", onVis); };
  PV.live.push(stop);
  return { cv, stop, setPaused: p => { paused = p; if (!p) { last = 0; kick(); } } };
}

function pvText(ctx, s, x, y, color = C.ink, size = 12, align = "left", weight = 600) {
  ctx.font = `${weight} ${size}px ui-monospace, Menlo, monospace`; ctx.fillStyle = color; ctx.textAlign = align; ctx.fillText(s, x, y);
}
function pvRound(ctx, x, y, w, h, r, fill, stroke, lw = 2) {
  ctx.beginPath(); ctx.roundRect(x, y, w, h, r);
  if (fill) { ctx.fillStyle = fill; ctx.fill(); }
  if (stroke) { ctx.strokeStyle = stroke; ctx.lineWidth = lw; ctx.stroke(); }
}
function pvBoard(ctx, x, y, w, h, label, usb = true) {
  pvRound(ctx, x, y, w, h, 8, C.pcb, C.edge);
  pvRound(ctx, x + w * .18, y + 8, w * .64, h * .36, 4, "#2b3a36", "#4b5e57", 1);
  pvText(ctx, label, x + w / 2, y + 8 + h * .2, "#9fb3aa", 10, "center", 700);
  if (usb) pvRound(ctx, x + w / 2 - 14, y + h - 4, 28, 14, 3, "#8fa0a4", "#c9d1d4", 1);
  for (let i = 0; i < 9; i++) { ctx.fillStyle = C.pad; ctx.beginPath(); ctx.arc(x + 8, y + h * .5 + i * 9, 2.4, 0, 6.3); ctx.arc(x + w - 8, y + h * .5 + i * 9, 2.4, 0, 6.3); ctx.fill(); }
}
function pvControls(host, buttons) {
  const bar = document.createElement("div"); bar.className = "pv__ctl";
  for (const b of buttons) {
    const el = document.createElement("button"); el.type = "button"; el.className = "pv__btn"; el.textContent = b.label;
    el.onclick = () => { b.on(el); bar.querySelectorAll(".pv__btn").forEach(x => x.classList.toggle("is-on", x === el && b.sticky)); };
    bar.append(el);
  }
  host.append(bar); return bar;
}
function pvConsole(ctx, x, y, w, h, lines, size = 11) {
  pvRound(ctx, x, y, w, h, 8, "#101614", "#2a3a34", 1);
  const n = Math.floor((h - 12) / (size + 4));
  lines.slice(-n).forEach((l, i) => pvText(ctx, typeof l === "string" ? l : l.t, x + 10, y + 16 + i * (size + 4), l.c || "#6fd3a1", size, "left", 500));
}
const hash01 = n => { const s = Math.sin(n * 127.1 + 311.7) * 43758.5453; return s - Math.floor(s); };

/* ----- 00 : câble USB et port série ----- */
function pvUsb(host, board) {
  let data = true;
  const st = pvStage(host, 640, 260, (ctx, t) => {
    pvRound(ctx, 24, 40, 170, 110, 10, "#18222e", "#3a4c5e"); pvRound(ctx, 6, 150, 206, 14, 6, "#223040", "#3a4c5e");
    pvText(ctx, "Ton Mac", 109, 100, C.muted, 13, "center", 700);
    pvBoard(ctx, 430, 40, 150, 170, `ESP32-${board.toUpperCase()}`);
    pvRound(ctx, 420, 190, 30, 16, 3, "#2a3a34", "#4b5e57", 1);
    ctx.strokeStyle = data ? C.trace : C.amber; ctx.lineWidth = 5; ctx.lineCap = "round"; ctx.setLineDash(data ? [] : [4, 8]);
    ctx.beginPath(); ctx.moveTo(194, 150); ctx.bezierCurveTo(300, 250, 330, 250, 440, 200); ctx.stroke(); ctx.setLineDash([]);
    if (data) for (let i = 0; i < 6; i++) {
      const u = ((t * .5 + i / 6) % 1), x = (1 - u) ** 3 * 194 + 3 * (1 - u) ** 2 * u * 300 + 3 * (1 - u) * u * u * 330 + u ** 3 * 440;
      const y = (1 - u) ** 3 * 150 + 3 * (1 - u) ** 2 * u * 250 + 3 * (1 - u) * u * u * 250 + u ** 3 * 200;
      ctx.fillStyle = i % 2 ? C.blue : C.trace; ctx.beginPath(); ctx.arc(x, y, 4, 0, 6.3); ctx.fill();
    }
    ctx.fillStyle = "#e5484d"; ctx.globalAlpha = .5 + .5 * Math.sin(t * 4); ctx.beginPath(); ctx.arc(560, 60, 4, 0, 6.3); ctx.fill(); ctx.globalAlpha = 1;
    pvText(ctx, data ? "câble de données" : "câble de charge seule", 320, 235, data ? C.trace : C.amber, 12, "center", 700);
    pvConsole(ctx, 24, 176, 240, 62, data ? ["$ uv run pio device list", { t: "/dev/cu.wchusbserial1130", c: C.trace }] : ["$ uv run pio device list", { t: "(aucun port série)", c: C.coral }]);
  });
  pvControls(host, [{ label: "Câble de données", sticky: true, on: () => { data = true; st.setPaused(false); } }, { label: "Câble de charge seule", sticky: true, on: () => { data = false; st.setPaused(false); } }]);
}

/* ----- 01 : Hello, identité de la puce et LED RGB ----- */
function pvHello(host, board) {
  const psram = board === "wrover" ? "PSRAM 8 Mo (4 Mo utilisables)" : "aucune PSRAM";
  const all = ["rst:0x1 (POWERON_RESET)", "=== ESP32 identity card ===", "chip   : ESP32-D0WD, 2 cœurs, 240 MHz", "flash  : 4 Mo", `psram  : ${psram}`, "mac    : 24:6F:28:xx:xx:xx", "loop() tourne : LED en arc-en-ciel"];
  pvStage(host, 640, 260, (ctx, t) => {
    pvBoard(ctx, 40, 30, 150, 190, `ESP32-${board.toUpperCase()}`);
    const hue = (t * 60) % 360;
    const g = ctx.createRadialGradient(115, 175, 2, 115, 175, 60); g.addColorStop(0, `hsla(${hue},100%,60%,.9)`); g.addColorStop(1, "transparent");
    ctx.fillStyle = g; ctx.beginPath(); ctx.arc(115, 175, 60, 0, 6.3); ctx.fill();
    ctx.fillStyle = `hsl(${hue},100%,62%)`; pvRound(ctx, 105, 168, 20, 14, 3, ctx.fillStyle);
    pvText(ctx, "LED de la carte", 115, 246, C.muted, 11, "center");
    pvConsole(ctx, 250, 24, 370, 212, all.slice(0, 1 + Math.floor((t * 1.2) % (all.length + 3))));
  });
}

/* ----- 02 : LED + résistance, commandes ----- */
function pvLed(host, board) {
  const s = { mode: "breathe", period: 400, level: 128, log: ["tape une commande…"] };
  const ledBright = t => {
    if (s.mode === "on") return 1; if (s.mode === "off") return 0;
    if (s.mode === "level") return s.level / 255;
    if (s.mode === "blink") return (t * 1000 % (s.period * 2)) < s.period ? 1 : 0;
    if (s.mode === "sos") { const u = (t * 1000 / 150) % 36 | 0; return [1,0,1,0,1,0,0,1,1,1,0,1,1,1,0,1,1,1,0,0,1,0,1,0,1,0,0,0,0,0,0,0,0,0,0,0][u] ? 1 : 0; }
    return .5 + .5 * Math.sin(t * 2.2);
  };
  const run = cmd => {
    const [c, a] = cmd.trim().toLowerCase().split(/\s+/);
    if (c === "blink") { s.mode = "blink"; s.period = Math.max(30, +a || 200); }
    else if (c === "sos") s.mode = "sos";
    else if (c === "level") { s.mode = "level"; s.level = Math.max(0, Math.min(255, Math.round((+a || 0) * 2.55))); }
    else if (c === "on" || c === "off") s.mode = c;
    else if (c === "breathe") s.mode = "breathe";
    else { s.log.push({ t: `commande inconnue : ${c || "?"}`, c: C.coral }); return; }
    s.log.push({ t: `> ${cmd.trim()}`, c: C.amber }); if (s.log.length > 6) s.log.shift();
  };
  pvStage(host, 640, 280, (ctx, t) => {
    const b = ledBright(t), gp = 4;
    pvRound(ctx, 20, 60, 340, 170, 10, "#1a2a26", "#2f4a42");
    for (let r = 0; r < 5; r++) for (let c = 0; c < 18; c++) { ctx.fillStyle = "#33463f"; ctx.fillRect(40 + c * 17, 82 + r * 14, 5, 5); ctx.fillRect(40 + c * 17, 150 + r * 14, 5, 5); }
    pvText(ctx, `GPIO ${gp}`, 40, 46, C.amber, 12, "left", 700);
    ctx.strokeStyle = C.amber; ctx.lineWidth = 3; ctx.beginPath(); ctx.moveTo(60, 52); ctx.lineTo(60, 120); ctx.lineTo(120, 120); ctx.stroke();
    pvRound(ctx, 120, 112, 56, 16, 6, "#d8b98a"); [["#8a4b1f"], ["#d0301f"], ["#e07a10"]].forEach((c, i) => { ctx.fillStyle = c[0]; ctx.fillRect(132 + i * 10, 112, 5, 16); });
    ctx.strokeStyle = C.amber; ctx.beginPath(); ctx.moveTo(176, 120); ctx.lineTo(250, 120); ctx.stroke();
    const g = ctx.createRadialGradient(270, 105, 2, 270, 105, 56); g.addColorStop(0, `rgba(255,90,80,${.85 * b})`); g.addColorStop(1, "transparent"); ctx.fillStyle = g; ctx.beginPath(); ctx.arc(270, 105, 56, 0, 6.3); ctx.fill();
    ctx.fillStyle = `rgb(${90 + 165 * b},${30 + 40 * b},${30 + 30 * b})`; ctx.beginPath(); ctx.roundRect(256, 80, 28, 38, [14, 14, 3, 3]); ctx.fill();
    ctx.strokeStyle = "#9db0a8"; ctx.lineWidth = 3; ctx.beginPath(); ctx.moveTo(262, 118); ctx.lineTo(262, 170); ctx.moveTo(278, 118); ctx.lineTo(278, 190); ctx.lineTo(300, 190); ctx.stroke();
    ctx.strokeStyle = "#9db0a8"; ctx.beginPath(); ctx.moveTo(262, 170); ctx.lineTo(262, 205); ctx.lineTo(60, 205); ctx.stroke();
    pvText(ctx, "GND", 40, 222, C.muted, 11, "left", 700); pvText(ctx, "220 Ω", 148, 148, C.muted, 11, "center"); pvText(ctx, "+", 266, 70, C.muted, 12, "center");
    pvText(ctx, `rapport cyclique ${Math.round(b * 255)} / 255`, 190, 258, C.muted, 11, "center");
    pvConsole(ctx, 390, 24, 236, 232, s.log);
    pvRound(ctx, 396, 226, 224, 24, 6, "#0c1411", "#2a3a34", 1); pvText(ctx, "blink 200 · sos · level 30 · on · off", 508, 242, C.muted, 10, "center", 500);
  });
  const bar = pvControls(host, ["breathe", "blink 200", "sos", "level 30", "on", "off"].map(c => ({ label: c, on: () => run(c) })));
  const inp = document.createElement("input"); inp.className = "pv__in"; inp.placeholder = "ou tape une commande + Entrée"; inp.setAttribute("aria-label", "Commande");
  inp.onkeydown = e => { if (e.key === "Enter" && inp.value.trim()) { run(inp.value); inp.value = ""; } };
  bar.append(inp);
}

/* ----- 03 / 03b : écran TFT ----- */
function pvDisplay(host, board, showcase) {
  pvStage(host, 480, 300, (ctx, t) => {
    pvRound(ctx, 0, 20, 480, 260, 16, "#05080c", "#2a3a34");
    const X = 20, Y = 40, W = 440, Hh = 220; ctx.save(); ctx.beginPath(); ctx.rect(X, Y, W, Hh); ctx.clip();
    const scr = showcase ? Math.floor(t / 4) % 4 : (t < 2.5 ? 0 : 1);
    if (scr === 0) { ["#ff0000", "#00ff00", "#0000ff"].forEach((c, i) => { ctx.fillStyle = c; ctx.fillRect(X + i * W / 3, Y, W / 3, Hh); }); }
    else if (scr === 1) {
      ctx.fillStyle = C.paper; ctx.fillRect(X, Y, W, Hh); ctx.strokeStyle = C.grid; ctx.lineWidth = 1;
      for (let i = 0; i <= 8; i++) { ctx.beginPath(); ctx.moveTo(X + i * W / 8, Y); ctx.lineTo(X + i * W / 8, Y + Hh); ctx.stroke(); } for (let i = 0; i <= 4; i++) { ctx.beginPath(); ctx.moveTo(X, Y + i * Hh / 4); ctx.lineTo(X + W, Y + i * Hh / 4); ctx.stroke(); }
      ctx.strokeStyle = C.trace; ctx.lineWidth = 2.5; ctx.beginPath(); for (let x = 0; x <= W; x += 3) { const y = Y + Hh / 2 + Math.sin((x / W) * 12 + t * 3) * 70 * (0.7 + 0.3 * Math.sin(t)); x ? ctx.lineTo(X + x, y) : ctx.moveTo(X + x, y); } ctx.stroke();
      pvText(ctx, `up ${Math.floor(t)}s`, X + 10, Y + 18, C.muted, 12); pvText(ctx, `${58 + Math.round(Math.sin(t) * 2)} fps`, X + W - 10, Y + 18, C.amber, 12, "right");
    } else if (scr === 2) { for (let x = 0; x < W; x += 4) { ctx.fillStyle = `hsl(${(x / W * 360 + t * 90) % 360},90%,55%)`; ctx.fillRect(X + x, Y, 4, Hh); } }
    else { ctx.fillStyle = C.paper; ctx.fillRect(X, Y, W, Hh); ctx.strokeStyle = C.trace; ctx.lineWidth = 2; ctx.beginPath(); ctx.arc(X + W / 2, Y + Hh / 2, 90, 0, 6.3); ctx.stroke(); ctx.fillStyle = "rgba(90,230,190,.3)"; ctx.beginPath(); ctx.moveTo(X + W / 2, Y + Hh / 2); ctx.arc(X + W / 2, Y + Hh / 2, 90, t * 3, t * 3 + .7); ctx.fill(); }
    ctx.restore();
    pvText(ctx, showcase ? ["barres", "oscilloscope", "dégradé", "radar"][Math.floor(t / 4) % 4] : "ST7789 · 240×135 · SPI", 240, 296, C.muted, 11, "center");
  });
}

/* ----- Wi-Fi : radar et liste de réseaux ----- */
function pvWifi(host, board, id) {
  if (id === "W3") return pvWeather(host);
  const nets = [["Livebox-7F2A", 6, -48, 1], ["FreeWifi_secure", 1, -61, 1], ["bench.local", 11, -39, 1], ["SFR_C9D1", 6, -72, 1], ["Cafe-Ouvert", 3, -80, 0], ["DIRECT-printer", 9, -66, 1]];
  let joined = false;
  const st = pvStage(host, 640, 300, (ctx, t) => {
    const cx = 150, cy = 150;
    ctx.strokeStyle = C.grid; ctx.lineWidth = 1; for (let r = 40; r <= 120; r += 40) { ctx.beginPath(); ctx.arc(cx, cy, r, 0, 6.3); ctx.stroke(); }
    ctx.beginPath(); ctx.moveTo(cx - 125, cy); ctx.lineTo(cx + 125, cy); ctx.moveTo(cx, cy - 125); ctx.lineTo(cx, cy + 125); ctx.stroke();
    const sw = t * 2.2; const g = ctx.createConicGradient(sw, cx, cy); g.addColorStop(0, "rgba(90,230,190,.4)"); g.addColorStop(.12, "rgba(90,230,190,0)"); g.addColorStop(1, "rgba(90,230,190,0)");
    ctx.fillStyle = g; ctx.beginPath(); ctx.arc(cx, cy, 125, 0, 6.3); ctx.fill();
    nets.forEach((n, i) => { const a = hash01(i + 3) * 6.28, d = (100 + n[2]) / 70 * 100 + 10; const px = cx + Math.cos(a) * d, py = cy + Math.sin(a) * d; const hit = ((sw - a) % 6.283 + 6.283) % 6.283; const al = Math.max(.25, 1 - hit / 4); ctx.fillStyle = `rgba(255,176,60,${al})`; ctx.beginPath(); ctx.arc(px, py, 5, 0, 6.3); ctx.fill(); });
    ctx.fillStyle = C.trace; ctx.beginPath(); ctx.arc(cx, cy, 5, 0, 6.3); ctx.fill();
    pvRound(ctx, 310, 20, 310, 260, 10, "#101614", "#2a3a34", 1);
    pvText(ctx, "SSID", 326, 44, C.muted, 10, "left", 700); pvText(ctx, "CAN", 480, 44, C.muted, 10, "left", 700); pvText(ctx, "SIGNAL", 610, 44, C.muted, 10, "right", 700);
    nets.forEach((n, i) => {
      const y = 70 + i * 30, dbm = n[2] + Math.round(Math.sin(t * 1.5 + i) * 3), q = Math.max(0, Math.min(4, Math.round((dbm + 90) / 14)));
      const mine = joined && i === 2; if (mine) pvRound(ctx, 316, y - 16, 298, 26, 6, "rgba(90,230,190,.14)");
      pvText(ctx, (n[3] ? "🔒 " : "   ") + n[0], 326, y, mine ? C.trace : C.ink, 12); pvText(ctx, String(n[1]), 480, y, C.muted, 12);
      for (let b = 0; b < 4; b++) { ctx.fillStyle = b < q ? C.trace : C.grid; ctx.fillRect(560 + b * 9, y - 4 - b * 3, 6, 4 + b * 3); }
      pvText(ctx, `${dbm}`, 548, y, C.muted, 10, "right");
    });
    pvText(ctx, joined ? "connecté · 192.168.1.42 · heure NTP " + new Date().toTimeString().slice(0, 8) : "scan 2,4 GHz en cours…", 326, 268, joined ? C.trace : C.amber, 11);
  });
  pvControls(host, [{ label: "Rejoindre bench.local", sticky: true, on: () => { joined = true; st.setPaused(false); } }, { label: "Scanner à nouveau", sticky: true, on: () => { joined = false; st.setPaused(false); } }]);
}
function pvWeather(host) {
  const cities = [["Paris", 14, "pluie"], ["Lyon", 17, "soleil"], ["Lille", 11, "nuages"]];
  pvStage(host, 640, 260, (ctx, t) => {
    const i = Math.floor(t / 3) % cities.length, c = cities[i];
    pvRound(ctx, 160, 20, 320, 220, 18, "#101a28", "#2c4058");
    pvText(ctx, c[0], 320, 60, C.ink, 20, "center", 800);
    if (c[2] === "soleil") { ctx.fillStyle = C.amber; ctx.beginPath(); ctx.arc(320, 128, 30 + Math.sin(t * 3) * 2, 0, 6.3); ctx.fill(); }
    else { ctx.fillStyle = "#8fa3bd"; [[300, 130, 26], [330, 122, 32], [356, 132, 22]].forEach(([x, y, r]) => { ctx.beginPath(); ctx.arc(x, y, r, 0, 6.3); ctx.fill(); }); }
    if (c[2] === "pluie") { ctx.strokeStyle = C.blue; ctx.lineWidth = 2; for (let k = 0; k < 6; k++) { const y = 165 + ((t * 60 + k * 11) % 40); ctx.beginPath(); ctx.moveTo(298 + k * 12, y); ctx.lineTo(294 + k * 12, y + 8); ctx.stroke(); } }
    pvText(ctx, `${c[1]} °C`, 320, 215, C.trace, 24, "center", 800);
    pvText(ctx, "requête HTTPS → API météo → JSON", 320, 252, C.muted, 11, "center");
  });
}

/* ----- RFID : lecteur RC522 et carte ----- */
function pvRfid(host, board, id) {
  const door = id === "R7", friends = id === "R8", r1 = id === "R1";
  const cards = [["04 A3 7F 2C", "Alice", true], ["D1 09 5E 88", "Inconnue", false]];
  pvStage(host, 640, 300, (ctx, t) => {
    const T = t % 9, ci = Math.floor(t / 9) % 2, card = cards[ci];
    pvRound(ctx, 30, 70, 200, 150, 8, C.rc, "#163f7c"); pvText(ctx, "RC522", 130, 100, "#cfe0ff", 14, "center", 800);
    for (let k = 0; k < 3; k++) { const a = ((t * .6 + k / 3) % 1); ctx.strokeStyle = `rgba(60,195,220,${.6 * (1 - a)})`; ctx.lineWidth = 2; ctx.beginPath(); ctx.arc(130, 150, 20 + a * 130, -.9, .9); ctx.stroke(); }
    const near = r1 ? 0 : T < 2 ? T / 2 : T < 6 ? 1 : Math.max(0, 1 - (T - 6) / 2);
    if (!r1) { const x = 560 - near * 250; pvRound(ctx, x - 40, 120, 90, 60, 8, "#f3f5f7", "#9aa8b0"); ctx.fillStyle = "#c9a227"; ctx.fillRect(x - 28, 134, 22, 18); pvText(ctx, door ? "BADGE" : friends ? card[1] : "carte", x + 6, 168, "#3a4650", 11, "center", 700); }
    const L = [];
    if (r1) { L.push("SPI → VersionReg"); if (T > 1) L.push({ t: "VersionReg 0x92: MFRC522 v2.0", c: C.trace }); if (T > 3) L.push("selftest…"); if (T > 5) L.push({ t: "self-test passed: 64/64", c: C.trace }); if (T > 7) L.push({ t: "loopback: 0 of 3200 bytes wrong", c: C.trace }); }
    else { if (near > .5) L.push("REQA → ATQA 0x0004"); if (T > 3) L.push("ANTICOLL → UID " + card[0]); if (T > 3.8) L.push("SELECT → SAK 0x08"); if (T > 4.4) L.push(door ? { t: card[2] ? "ACCÈS AUTORISÉ" : "ACCÈS REFUSÉ", c: card[2] ? C.trace : C.coral } : friends ? { t: `Bonjour ${card[1]}`, c: C.amber } : { t: "carte lue", c: C.trace }); }
    pvConsole(ctx, 330, 24, 290, 130, L.length ? L : ["en attente d'une carte…"]);
    if (door) { ctx.fillStyle = T > 4.4 ? (card[2] ? C.trace : C.coral) : "#2a3a34"; ctx.beginPath(); ctx.arc(475, 220, 26, 0, 6.3); ctx.fill(); pvText(ctx, "porte", 475, 268, C.muted, 11, "center"); }
    else pvText(ctx, "13,56 MHz", 130, 250, C.muted, 11, "center");
  });
}

/* ----- Bluetooth LE : annonces et connexion ----- */
function pvBle(host, board, id) {
  const devs = [["Casque BT", -52], ["Montre", -63], ["Capteur T°", -71], ["Clavier", -78]];
  let linked = false;
  const st = pvStage(host, 640, 300, (ctx, t) => {
    pvBoard(ctx, 60, 70, 130, 160, `ESP32-${board.toUpperCase()}`, false);
    for (let k = 0; k < 4; k++) { const a = (t * .7 + k / 4) % 1; ctx.strokeStyle = `rgba(107,155,255,${.7 * (1 - a)})`; ctx.lineWidth = 2; ctx.beginPath(); ctx.arc(125, 90, 14 + a * 110, 0, 6.3); ctx.stroke(); }
    ctx.fillStyle = C.ble || C.blue; pvText(ctx, "ESP32-Bench · annonce toutes les 100 ms", 125, 255, C.blue, 11, "center", 700);
    pvRound(ctx, 330, 20, 290, 260, 10, "#101614", "#2a3a34", 1);
    pvText(ctx, linked ? "GATT : services" : "appareils vus", 346, 44, C.muted, 10, "left", 700);
    if (!linked) devs.forEach((d, i) => { const y = 74 + i * 38, rssi = d[1] + Math.round(Math.sin(t * 2 + i) * 3), q = Math.max(0, Math.min(5, Math.round((rssi + 95) / 9))); pvText(ctx, d[0], 346, y, C.ink, 13); pvText(ctx, `${rssi} dBm`, 520, y, C.muted, 11); for (let b = 0; b < 5; b++) { ctx.fillStyle = b < q ? C.blue : C.grid; ctx.fillRect(572 + b * 8, y - 4 - b * 2, 5, 4 + b * 2); } });
    else { ["0x180F  Batterie : " + (80 + Math.round(Math.sin(t) * 4)) + " %", "0x181A  Environnement : " + (21 + Math.sin(t) * 0.8).toFixed(1) + " °C", "0x1812  HID : clavier", "nRF Connect ↔ ESP32 : connecté"].forEach((l, i) => pvText(ctx, l, 346, 78 + i * 38, i === 3 ? C.trace : C.ink, 12)); ctx.strokeStyle = C.trace; ctx.lineWidth = 3; ctx.setLineDash([6, 6]); ctx.lineDashOffset = -t * 20; ctx.beginPath(); ctx.moveTo(195, 150); ctx.lineTo(325, 150); ctx.stroke(); ctx.setLineDash([]); }
  });
  pvControls(host, [{ label: "Scanner", sticky: true, on: () => { linked = false; st.setPaused(false); } }, { label: "Se connecter", sticky: true, on: () => { linked = true; st.setPaused(false); } }]);
}

/* ----- Son : micro, oscilloscope, spectre, niveau ----- */
function pvSound(host, board, id) {
  const s = { clap: 0, whistle: false };
  const st = pvStage(host, 640, 320, (ctx, t, dt) => {
    s.clap = Math.max(0, s.clap - dt * 1.8);
    const amp = .18 + s.clap * .8 + (s.whistle ? .45 : 0);
    pvRound(ctx, 20, 20, 440, 140, 8, C.paper, "#2a3a34", 1);
    ctx.strokeStyle = C.grid; ctx.lineWidth = 1; ctx.beginPath(); ctx.moveTo(20, 90); ctx.lineTo(460, 90); ctx.stroke();
    ctx.strokeStyle = C.trace; ctx.lineWidth = 2; ctx.beginPath();
    for (let x = 0; x <= 440; x += 2) { const f = s.whistle ? 22 + Math.sin(t) * 4 : 8; const v = Math.sin(x / 440 * f * 6.283 + t * 14) * amp + (hash01(x + Math.floor(t * 30)) - .5) * (s.clap * .9 + .06); const y = 90 - v * 62; x ? ctx.lineTo(20 + x, y) : ctx.moveTo(20 + x, y); } ctx.stroke();
    pvText(ctx, "micro I²S (INMP441)", 30, 38, C.muted, 10);
    pvRound(ctx, 20, 176, 440, 124, 8, C.paper, "#2a3a34", 1);
    for (let i = 0; i < 44; i++) { const peak = s.whistle ? Math.exp(-((i - (14 + Math.sin(t) * 3)) ** 2) / 4) : Math.exp(-i / 14); const v = Math.min(1, peak * (.35 + s.clap * .9 + .2) + hash01(i + Math.floor(t * 20)) * .08 + s.clap * .25); ctx.fillStyle = `hsl(${170 - v * 140},80%,55%)`; ctx.fillRect(30 + i * 9.8, 290 - v * 100, 7, v * 100); }
    pvText(ctx, "spectre (FFT)", 30, 194, C.muted, 10);
    const db = Math.round(38 + amp * 55); pvRound(ctx, 490, 20, 130, 280, 8, "#101614", "#2a3a34", 1);
    pvText(ctx, `${db} dB`, 555, 56, db > 75 ? C.coral : C.trace, 20, "center", 800);
    for (let i = 0; i < 12; i++) { ctx.fillStyle = (db - 30) / 4 > i ? (i > 9 ? C.coral : i > 7 ? C.amber : C.trace) : "#1e2e2a"; ctx.fillRect(520, 270 - i * 17, 70, 12); }
    if (s.clap > .5) pvText(ctx, "CLAP !", 250, 120, C.amber, 24, "center", 800);
    if (s.whistle) pvText(ctx, "sifflet détecté", 250, 120, C.pink, 16, "center", 800);
  });
  pvControls(host, [{ label: "Applaudir", on: () => { s.clap = 1; st.setPaused(false); } }, { label: "Siffler", sticky: true, on: () => { s.whistle = true; st.setPaused(false); } }, { label: "Silence", sticky: true, on: () => { s.whistle = false; s.clap = 0; st.setPaused(false); } }]);
}

// Point d'entrée : monte l'aperçu qui correspond à la leçon (renvoie false s'il n'y en a pas)
function mountPreview(host, lesson, board) {
  const id = lesson.id, k = id[0];
  if (id === "00") pvUsb(host, board);
  else if (id === "01") pvHello(host, board);
  else if (id === "02") pvLed(host, board);
  else if (id === "03" || id === "03b") pvDisplay(host, board, id === "03b");
  else if (k === "W") pvWifi(host, board, id);
  else if (k === "R") pvRfid(host, board, id);
  else if (k === "B") pvBle(host, board, id);
  else if (k === "S") pvSound(host, board, id);
  else return false;
  return true;
}
