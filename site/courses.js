/* ---------- cours (adaptés du labo esp-labs ESP32-S3 à ta carte) ---------- */

const BOARD_KEY = "esp32-board";
const STEPS_KEY = "esp32-course-steps";
const BOARD_INFO = {
  wroom: {
    label: "ESP32-WROOM", short: "WROOM",
    facts: ["Flash 4 Mo, aucune PSRAM", "520 Ko de RAM : écran dessiné par bandes", "GPIO 16 et 17 libres, mais ce cours ne les utilise pas (même câblage que le WROVER)"],
  },
  wrover: {
    label: "ESP32-WROVER", short: "WROVER",
    facts: ["Flash 4 Mo, PSRAM 8 Mo (4 Mo utilisables)", "GPIO 16 et 17 pris par la PSRAM : jamais utilisés ici", "Carte du kit Freenove"],
  },
};
const COMMON_FACTS = ["Wi-Fi 2,4 GHz, Bluetooth Classic + BLE", "Pas d'USB natif : convertisseur USB-série CH340 / CP2102", "GPIO 34 à 39 : entrées seulement, sans résistance interne"];
const WHERE_LABELS = { kit: "Dans le kit", buy: "À acheter" };
const courseUi = { track: null, lesson: null, variant: null, data: {}, loading: null };

const courseBoard = () => {
  try { const b = localStorage.getItem(BOARD_KEY); if (b in BOARD_INFO) return b; } catch {}
  return "wrover";
};
const setCourseBoard = b => { try { localStorage.setItem(BOARD_KEY, b); } catch {} };
const stepsDone = () => { try { return JSON.parse(localStorage.getItem(STEPS_KEY) || "{}"); } catch { return {}; } };
const stepKey = (board, lesson, variant, i) => `${board}:${lesson.id}${variant ? `.${variant}` : ""}-${i}`;

function loadCourses(board) {
  if (courseUi.data[board]) return courseUi.data[board];
  if (courseUi.loading !== board) {
    courseUi.loading = board;
    fetch(`/api/courses?board=${board}`).then(r => { if (!r.ok) throw new Error(); return r.json(); })
      .then(d => { courseUi.data[board] = d; })
      .catch(() => { courseUi.data[board] = { error: true }; })
      .finally(() => { courseUi.loading = null; if (route() === "cours") render(); });
  }
  return null;
}

const richP = (cls, html) => h("p", { class: cls, html });
const lessonsOf = (data, track) => (data.lessons[track.id] || []);

function lessonProgress(board, l) {
  const done = stepsDone();
  const variants = l.variants?.length ? l.variants : [{ key: "", steps: l.steps }];
  let total = 0, ticked = 0;
  for (const v of variants) {
    const steps = v.steps || l.steps || [];
    total += steps.length;
    steps.forEach((_, i) => { if (done[stepKey(board, l, v.key, i)]) ticked++; });
  }
  return { total, ticked };
}

const TRACK_FR = {
  intro: ["Intro", "Outils, premier programme, premier circuit"],
  display: ["Écran et entrées", "L'écran 1,9″ et les boutons"],
  wifi: ["Wi-Fi", "Scanner, se connecter, servir des pages, mettre à jour en l'air"],
  rfid: ["RFID et NFC", "Cartes, badges et champ 13,56 MHz"],
  ble: ["Bluetooth LE", "Écouter, appairer, piloter : téléphones, claviers, musique"],
  sound: ["Son", "Entendre, mesurer, applaudir, enregistrer, voir la hauteur, jouer"],
};
const trackFr = t => ({ ...t, title: TRACK_FR[t.id]?.[0] || t.title, blurb: TRACK_FR[t.id]?.[1] || t.blurb });
const TRACK_ICON = { intro: "play", display: "chip", wifi: "zap", rfid: "lock", ble: "repeat", sound: "volume" };

/* ---------- brochage de la carte (ESP32 DevKit, USB en bas) ---------- */
const HEADER = {
  L: ["3V3", "EN", "36", "39", "34", "35", "32", "33", "25", "26", "27", "14", "12", "GND", "13", "9", "10", "11", "5V"],
  R: ["GND", "23", "22", "1", "3", "21", "GND", "19", "18", "5", "17", "16", "4", "0", "2", "15", "8", "7", "6"],
};
const PIN_ALIAS = { "1": "TX 1", "3": "RX 3", "36": "VP 36", "39": "VN 39", "9": "D2", "10": "D3", "11": "CMD", "8": "D1", "7": "D0", "6": "CLK", EN: "EN" };
const AVOID = new Set(["0", "2", "12", "15", "1", "3", "6", "7", "8", "9", "10", "11", "EN"]);
const INPUT_ONLY = new Set(["34", "35", "36", "39"]);
function pinClass(pin, board) {
  if (pin === "3V3" || pin === "5V") return "pwr";
  if (pin === "GND") return "gnd";
  if (AVOID.has(pin) || (board === "wrover" && (pin === "16" || pin === "17"))) return "bad";
  if (INPUT_ONLY.has(pin)) return "inp";
  return "ok";
}
const WIRE_COLOR = role => {
  const r = role.toUpperCase();
  if (/GND|\bG$|−/.test(r) && !/\+/.test(r)) return "var(--w-gnd)";
  if (/VCC|3\.3V|VIN|\+|5V/.test(r)) return "var(--w-vcc)";
  if (/SCL|SCK|CLK|BCLK/.test(r)) return "var(--w-scl)";
  if (/SDA|MOSI|DIN|\bSD\b|\bDO\b|MISO/.test(r)) return "var(--w-sda)";
  if (/RES|RST/.test(r)) return "var(--w-res)";
  if (/\bDC\b|WS|LRC/.test(r)) return "var(--w-dc)";
  if (/\bCS\b/.test(r)) return "var(--w-cs)";
  if (/BLK/.test(r)) return "var(--w-blk)";
  if (/BTN|BOOT|IRQ/.test(r)) return "var(--w-btn)";
  return "var(--w-scl)";
};

// Place chaque broche d'une leçon sur l'en-tête (le GND choisit le côté le plus proche des autres broches).
function placePins(pins) {
  const rightCount = pins.filter(p => HEADER.R.includes(p.pin) && !HEADER.L.includes(p.pin)).length;
  const leftCount = pins.filter(p => HEADER.L.includes(p.pin) && p.pin !== "GND" && p.pin !== "3V3").length;
  const gndSide = rightCount > leftCount ? "R" : "L";
  const out = new Map();
  for (const p of pins) {
    let side, idx;
    if (p.pin === "GND") { side = gndSide; idx = side === "L" ? 13 : 6; }
    else if (HEADER.L.includes(p.pin)) { side = "L"; idx = HEADER.L.indexOf(p.pin); }
    else if (HEADER.R.includes(p.pin)) { side = "R"; idx = HEADER.R.indexOf(p.pin); }
    else continue;
    const k = `${side}${idx}`;
    const e = out.get(k) || { side, idx, pin: p.pin, roles: [] };
    if (!e.roles.includes(p.role)) e.roles.push(p.role);
    out.set(k, e);
  }
  return [...out.values()];
}

function boardSvg(board, pins) {
  const used = new Map(placePins(pins).map(e => [`${e.side}${e.idx}`, e]));
  const ROW = 21, TOP = 62, N = HEADER.L.length, BX = 150, BW = 120;
  const bodyH = N * ROW + 24, H = TOP + bodyH + 44;
  const lx = BX + 14, rx = BX + BW - 14;
  let s = `<svg class="bd" viewBox="0 0 360 ${H}" role="img" aria-label="Brochage de la carte ${esc(BOARD_INFO[board].label)} avec les broches de la leçon">`;
  s += `<rect class="bd__body" x="${BX}" y="40" width="${BW}" height="${bodyH + 30}" rx="8"/>`;
  s += `<path class="bd__ant" d="M${BX + 26} 54h10v-8h10v8h10v-8h10v8h10v-8h10v8h10"/>`;
  s += `<rect class="bd__mod" x="${BX + 20}" y="58" width="${BW - 40}" height="52" rx="4"/>`;
  s += `<text class="bd__modt" x="${BX + BW / 2}" y="80" text-anchor="middle">ESP32</text><text class="bd__modt" x="${BX + BW / 2}" y="94" text-anchor="middle">${esc(BOARD_INFO[board].short)}</text>`;
  s += `<rect class="bd__usb" x="${BX + BW / 2 - 18}" y="${TOP + bodyH - 6}" width="36" height="22" rx="3"/><text class="bd__lbl" x="${BX + BW / 2}" y="${TOP + bodyH + 30}" text-anchor="middle">USB</text>`;
  for (const side of ["L", "R"]) {
    HEADER[side].forEach((pin, i) => {
      const y = TOP + 10 + i * ROW, x = side === "L" ? lx : rx;
      const e = used.get(`${side}${i}`);
      const cls = pinClass(pin, board);
      const label = PIN_ALIAS[pin] || pin;
      const tx = side === "L" ? BX - 6 : BX + BW + 6, anc = side === "L" ? "end" : "start";
      if (e) {
        const role = e.roles.length > 2 ? `${e.roles.slice(0, 2).join(" · ")}…` : e.roles.join(" · ");
        const w = Math.max(40, role.length * 6.6 + 14);
        const x0 = side === "L" ? 2 : 358 - w;
        s += `<line class="bd__lead" x1="${side === "L" ? x0 + w : x}" x2="${side === "L" ? x : x0}" y1="${y}" y2="${y}"/>`;
        s += `<g class="bd__tag bd__tag--${cls}"><rect x="${x0}" y="${y - 10}" width="${w}" height="20" rx="6"/><text x="${x0 + w / 2}" y="${y + 4}" text-anchor="middle">${esc(role)}</text></g>`;
        s += `<circle class="bd__used" cx="${x}" cy="${y}" r="9"/><circle class="bd__pin bd__pin--${cls}" cx="${x}" cy="${y}" r="5.5"/>`;
        s += `<text class="bd__lbl bd__lbl--on" x="${side === "L" ? x + 12 : x - 12}" y="${y + 4}" text-anchor="${side === "L" ? "start" : "end"}">${esc(label)}</text>`;
      } else {
        s += `<circle class="bd__pin bd__pin--${cls}" cx="${x}" cy="${y}" r="4"/>`;
        s += `<text class="bd__lbl" x="${tx}" y="${y + 4}" text-anchor="${anc}">${esc(label)}</text>`;
      }
    });
  }
  return `${s}</svg>`;
}

/* ---------- schéma de câblage : carte → composant, un fil par broche ---------- */
function wiringSvg(board, l, body) {
  const pins = body.pins || [];
  if (!pins.length) return null;
  const onBoard = pins.filter(p => p.role === "BOOT");
  const rows = pins.filter(p => p.role !== "BOOT");
  if (!rows.length) return null;
  const ROW = 34, TOP = 56, W = 560, H = TOP + rows.length * ROW + 26;
  const compName = (l.requires || []).filter(r => !r.optional).map(r => r.label.split(" (")[0]).join(" + ") || "Composant";
  let s = `<svg class="wr" viewBox="0 0 ${W} ${H}" role="img" aria-label="Schéma de câblage">`;
  s += `<rect class="wr__box" x="6" y="30" width="150" height="${rows.length * ROW + 22}" rx="10"/><text class="wr__t" x="81" y="22" text-anchor="middle">ESP32-${esc(BOARD_INFO[board].short)}</text>`;
  s += `<rect class="wr__box" x="404" y="30" width="150" height="${rows.length * ROW + 22}" rx="10"/><text class="wr__t" x="479" y="22" text-anchor="middle">${esc(compName.length > 26 ? `${compName.slice(0, 25)}…` : compName)}</text>`;
  rows.forEach((p, i) => {
    const y = TOP + i * ROW, c = WIRE_COLOR(p.role);
    const left = /^\d+$/.test(p.pin) ? `GPIO ${p.pin}` : p.pin;
    s += `<path class="wr__wire" d="M156 ${y} C 260 ${y}, 300 ${y}, 404 ${y}" stroke="${c}"/>`;
    s += `<circle cx="156" cy="${y}" r="5" fill="${c}" class="wr__dot"/><circle cx="404" cy="${y}" r="5" fill="${c}" class="wr__dot"/>`;
    s += `<text class="wr__pin" x="144" y="${y + 4}" text-anchor="end">${esc(left)}</text>`;
    s += `<text class="wr__pin" x="416" y="${y + 4}">${esc(p.role)}</text>`;
  });
  if (onBoard.length) s += `<text class="wr__note" x="6" y="${H - 4}">${esc(onBoard.map(p => `GPIO ${p.pin} · bouton ${p.role} (sur la carte)`).join(" ; "))}</text>`;
  return `${s}</svg>`;
}

/* ---------- données de progression ---------- */
function allLessons(data) { return data.tracks.flatMap(t => lessonsOf(data, t)).filter(l => l.kind !== "planned"); }
const lessonDone = (board, l) => { const p = lessonProgress(board, l); return p.total > 0 && p.ticked === p.total; };
function trackProgress(board, data, track) {
  const ls = lessonsOf(data, track).filter(l => l.kind !== "planned");
  return { total: ls.length, done: ls.filter(l => lessonDone(board, l)).length, segs: ls.map(l => lessonDone(board, l) ? 2 : lessonProgress(board, l).ticked ? 1 : 0) };
}

function copyText(text, btn) {
  const ok = () => { btn.textContent = "Copié"; setTimeout(() => { btn.textContent = "Copier"; }, 1400); };
  if (navigator.clipboard?.writeText) { navigator.clipboard.writeText(text).then(ok, () => {}); return; }
  const ta = h("textarea", { style: "position:fixed;opacity:0" }); ta.value = text; document.body.append(ta); ta.select();
  try { document.execCommand("copy"); ok(); } catch {} ta.remove();
}

/* ---------- accueil des cours ---------- */
function boardPicker(board) {
  return h("div", { class: "toolbar", role: "group", "aria-label": "Choisir ta carte" },
    Object.entries(BOARD_INFO).map(([key, info]) => h("button", {
      class: "pill", type: "button", "aria-pressed": String(board === key), "data-fid": `board-${key}`,
      onclick: () => { setCourseBoard(key); courseUi.lesson = null; render(`board-${key}`); },
    }, info.label)));
}

function hardwareBadges(l) {
  if (!l.requires?.length) return null;
  return h("span", { class: "badges" }, l.requires.map(r =>
    h("span", { class: `badge ${r.where === "kit" ? "badge--ok" : "badge--warn"}`, title: r.label },
      `${r.label.split(" (")[0]} · ${WHERE_LABELS[r.where]}${r.optional ? " · facultatif" : ""}`)));
}

function trackChips(board, data, current) {
  return h("div", { class: "cl-tracks", role: "tablist", "aria-label": "Parcours" }, data.tracks.map(trackFr).map(t => {
    const lessons = lessonsOf(data, t);
    const soon = !lessons.some(l => l.kind !== "planned");
    const pr = trackProgress(board, data, t);
    return h("button", {
      class: `cl-track${t.id === current ? " is-on" : ""}${soon ? " is-soon" : ""}`, type: "button", role: "tab",
      "aria-selected": String(t.id === current), disabled: soon, style: `--tc: var(${t.color || "--ok"})`, "data-fid": `track-${t.id}`,
      onclick: () => { courseUi.track = t.id; courseUi.lesson = null; render(`track-${t.id}`); },
    },
      h("span", { class: "cl-track__ic", html: icon(TRACK_ICON[t.id] || "chip") }),
      h("span", { class: "cl-track__name" }, t.title),
      soon ? h("span", { class: "cl-track__n" }, "bientôt") : [
        h("span", { class: "cl-segs", "aria-hidden": "true" }, pr.segs.map(v => h("i", { class: v === 2 ? "on" : v === 1 ? "half" : "" }))),
        h("span", { class: "cl-track__n" }, `${pr.done}/${pr.total}`)]);
  }));
}

function timeline(board, data, track, currentId) {
  const lessons = lessonsOf(data, track);
  return h("ol", { class: "cl-line", style: `--tc: var(${track.color || "--ok"})`, "aria-label": `Leçons : ${track.title}` }, lessons.map(l => {
    const planned = l.kind === "planned";
    const done = !planned && lessonDone(board, l);
    const p = planned ? null : lessonProgress(board, l);
    return h("li", {},
      h("button", {
        class: `cl-node${l.id === currentId ? " is-on" : ""}${done ? " is-done" : ""}${planned ? " is-soon" : ""}`, type: "button", disabled: planned,
        "aria-current": l.id === currentId ? "step" : null, "data-fid": `lesson-${l.id}`,
        onclick: () => { courseUi.lesson = l.id; courseUi.variant = null; render(); window.scrollTo({ top: 0 }); },
      },
        h("span", { class: "cl-node__dot" }, done ? h("span", { html: icon("check") }) : h("span", {}, l.id)),
        h("span", { class: "cl-node__t" }, l.title),
        !planned && p.total ? h("span", { class: "cl-node__p" }, `${p.ticked}/${p.total}`) : planned ? h("span", { class: "cl-node__p" }, "à venir") : null));
  }));
}

function boardFacts(board) {
  const info = BOARD_INFO[board];
  return h("details", { class: "cl-facts glass" },
    h("summary", {}, `Ta carte : ${info.label}`, h("span", { class: "cl-facts__hint" }, "voir les particularités")),
    h("ul", { class: "course-facts" }, [...info.facts, ...COMMON_FACTS].map(f => h("li", {}, f))));
}

function legend() {
  const items = [["use", "utilisée dans cette leçon"], ["ok", "GPIO sûr"], ["inp", "entrée seule"], ["bad", "à éviter"], ["pwr", "alimentation"], ["gnd", "masse"]];
  return h("ul", { class: "bd-legend" }, items.map(([k, t]) => h("li", {}, h("i", { class: `bd-sw bd-sw--${k}` }), t)));
}

/* ---------- page d'une leçon ---------- */
function secHead(n, ic, title, id) {
  return h("div", { class: "cl-sec__head", id },
    h("span", { class: "cl-sec__ic", html: icon(ic) }),
    h("span", { class: "cl-sec__n" }, String(n).padStart(2, "0")),
    h("h3", {}, title));
}

function lessonPage(board, data, l) {
  const variants = l.variants || [];
  const vkey = variants.length ? (variants.find(v => v.key === courseUi.variant)?.key ?? variants[0].key) : null;
  const v = variants.find(x => x.key === vkey);
  const body = { ...l, ...(v || {}) };
  const track = trackFr(data.tracks.find(t => t.id === l.track));
  const list = lessonsOf(data, track);
  const pos = list.findIndex(x => x.id === l.id);
  const next = list.slice(pos + 1).find(x => x.kind !== "planned");
  const done = stepsDone();
  const prog = lessonProgress(board, l);
  const wiring = wiringSvg(board, l, body);
  const frag = document.createDocumentFragment();
  let n = 0;
  const sections = [];
  const add = (key, label, ic, node) => { n += 1; sections.push({ key, label, ic }); return h("section", { class: "cl-sec", "aria-labelledby": `sec-${key}` }, secHead(n, ic, label, `sec-${key}`), node); };

  frag.append(h("div", { class: "toolbar" },
    h("button", { class: "btn", type: "button", "data-fid": "course-back", onclick: () => { courseUi.lesson = null; render(); } }, "← Tous les cours"),
    h("span", { class: "toolbar__count" }, data.label)));
  frag.append(trackChips(board, data, l.track), timeline(board, data, track, l.id));

  const tabsHost = h("nav", { class: "cl-tabs glass", "aria-label": "Sections de la leçon" });
  frag.append(tabsHost);

  const secs = [];
  const pending = [];
  const goal = h("div", { class: "cl-card cl-hero", style: `--tc: var(${track.color || "--ok"})` },
    h("div", { class: "cl-hero__top" },
      h("span", { class: "cl-hero__ic" }, h("b", {}, l.id)),
      h("div", {},
        h("p", { class: "cl-kicker" }, `${track.title} · leçon ${pos + 1} sur ${list.length}`),
        h("h2", { class: "course-title", html: body.heading || l.title }))),
    body.goal && richP("course-goal", body.goal),
    body.goalLine && richP("course-goal course-goal--line", body.goalLine),
    hardwareBadges(l),
    l.adapt?.length ? h("div", { class: "course-adapt" }, h("h4", {}, `Sur ta carte ${data.label.replace("ESP32-", "")}`), h("ul", { class: "course-notes" }, l.adapt.map(t => h("li", { html: t })))) : null,
    body.pins?.length ? h("div", {}, h("p", { class: "cl-label" }, "Sur la carte"), h("div", { class: "cl-chips" }, body.pins.map(p =>
      h("span", { class: `cl-pin cl-pin--${p.kind || "io"}` }, h("b", {}, /^\d+$/.test(p.pin) ? `GPIO ${p.pin}` : p.pin), p.role)))) : null,
    body.learn?.length ? h("div", {}, h("p", { class: "cl-label" }, "Tu vas apprendre"), h("div", { class: "cl-chips" }, body.learn.map(t => h("span", { class: "cl-chip", html: t })))) : null,
    body.goalCheck?.length ? h("div", {}, h("p", { class: "cl-label" }, "Tu as réussi quand"), h("ul", { class: "course-notes" }, body.goalCheck.map(t => h("li", { html: t })))) : null,
    body.cmd ? h("div", { class: "cl-cmd" }, h("code", {}, body.cmd), h("button", { class: "cl-cmd__copy", type: "button", onclick: e => copyText(body.cmd, e.currentTarget) }, "Copier")) : null,
    body.cmd ? h("p", { class: "card__sub" }, "Commande du labo d'origine (PlatformIO). Avec ton kit, reporte le même code dans un sketch Arduino pour ta carte.") : null);
  frag.append(variants.length ? h("div", { class: "toolbar", role: "group", "aria-label": "Variante" },
    variants.map(x => h("button", { class: "pill", type: "button", "aria-pressed": String(x.key === vkey), onclick: () => { courseUi.variant = x.key; render(); } }, x.label || x.short))) : "");

  const goalSec = h("section", { class: "cl-sec cl-sec--goal", id: "sec-objectif" }, goal);
  sections.push({ key: "objectif", label: "Objectif", ic: "star" });
  secs.push(goalSec);

  if (body.wiring) secs.push(add("cablage", "Câblage", "plug", h("div", { class: "course-table-wrap" }, h("table", { class: "course-table" },
    body.wiring.head && h("thead", {}, h("tr", {}, body.wiring.head.map(c => h("th", { html: c })))),
    h("tbody", {}, body.wiring.rows.map(r => h("tr", {}, r.map(c => h("td", { html: c })))))))));
  else if (wiring) secs.push(add("cablage", "Câblage", "plug", h("p", { class: "card__sub" }, "Les fils sont décrits dans le schéma ci-dessous.")));

  if (body.steps?.length) secs.push(add("etapes", "Étapes", "list", h("div", {},
    h("ol", { class: "cl-steps" }, body.steps.map((s, i) => {
      const key = stepKey(board, l, vkey, i);
      return h("li", {}, h("label", {},
        h("input", {
          type: "checkbox", checked: !!done[key],
          onchange: e => {
            const all = stepsDone();
            if (e.target.checked) all[key] = 1; else delete all[key];
            try { localStorage.setItem(STEPS_KEY, JSON.stringify(all)); } catch {}
            const p = lessonProgress(board, l);
            document.querySelectorAll("[data-steps]").forEach(x => { x.textContent = `${p.ticked}/${p.total}`; });
          },
        }),
        h("span", { class: "cl-steps__n" }, String(i + 1).padStart(2, "0")),
        h("span", { html: s })));
    })),
    h("p", { class: "card__sub" }, "Les coches sont enregistrées dans ce navigateur."))));

  if (body.commands?.length) secs.push(add("commandes", "Commandes, dans l'ordre", "code", h("ul", { class: "course-cmds" }, body.commands.map(c => h("li", {},
    h("code", { class: "course-cmd", html: c.command }), h("p", { html: c.does }),
    c.see && richP("course-see", `<b>Tu dois voir :</b> ${c.see}`), c.fix && richP("course-fix", `<b>Sinon :</b> ${c.fix}`))))));

  if (wiring) secs.push(add("schema", "Schéma : ce que tu dois voir", "chip", h("div", { class: "wr-wrap" }, h("div", { html: wiring }), h("p", { class: "card__sub" }, "Un fil par broche, aux couleurs de l'établi : rouge alimentation, noir masse, jaune horloge, bleu données, orange reset, vert DC, violet CS."))));

  if (!["planned"].includes(l.kind) && /^(0[0-3]|03b|[WRBS]\d)/.test(l.id)) {
    const host = h("div", { class: "pv" });
    const cap = h("p", { class: "card__sub" }, "Simulation animée : elle ressemble à ce que tu verras sur la carte et dans le moniteur série. Les valeurs sont illustratives.");
    pending.push(() => mountPreview(host, l, board));
    secs.push(add("apercu", "Aperçu animé", "play", h("div", {}, host, cap)));
  }

  if (body.panels?.length) secs.push(add("savoir", "À savoir", "bulb", h("div", {}, body.panels.map(p => h("div", { class: "course-panel" }, h("h4", { html: p.title }), p.intro && richP("", p.intro))), h("p", { class: "card__sub" }, data.noWidgetNote))));
  if (body.note) secs.push(h("div", { class: "course-note" }, h("b", {}, "À noter. "), h("span", { html: body.note })));

  tabsHost.append(...sections.map((sc, i) => h("a", { class: `cl-tab${i === 0 ? " is-on" : ""}`, href: `#sec-${sc.key}`, onclick: e => { e.preventDefault(); document.getElementById(`sec-${sc.key}`)?.scrollIntoView({ behavior: "smooth", block: "start" }); tabsHost.querySelectorAll(".cl-tab").forEach(t => t.classList.toggle("is-on", t === e.currentTarget)); } },
    h("span", { html: icon(sc.ic) }), sc.label, sc.key === "etapes" ? h("span", { class: "cl-tab__n", "data-steps": "1" }, `${prog.ticked}/${prog.total}`) : null)));

  const main = h("div", { class: "cl-main" }, secs,
    h("div", { class: "cl-nav" },
      next ? h("button", { class: "btn btn--primary", type: "button", "data-fid": "course-next", onclick: () => { courseUi.lesson = next.id; courseUi.variant = null; render(); window.scrollTo({ top: 0 }); } }, `Leçon ${next.id} : ${next.title} →`) : h("span", { class: "card__sub" }, "Dernière leçon de ce parcours.")));
  const aside = h("aside", { class: "cl-aside glass" },
    h("div", { html: boardSvg(board, body.pins || []) }), legend());
  frag.append(h("div", { class: "cl-grid" }, aside, main));
  queueMicrotask(() => setTimeout(() => pending.forEach(f => f()), 0));
  return frag;
}

function renderCourses() {
  stopPreviews();
  const board = courseBoard();
  const data = loadCourses(board);
  const frag = document.createDocumentFragment();
  frag.append(h("div", { class: "greet" },
    h("h2", {}, "Cours ESP32"),
    h("p", {}, "Les labos esp-labs (intro, écran, Wi-Fi, RFID, Bluetooth LE, son), réécrits pour ta carte : mêmes parcours, brochage et schémas adaptés.")));
  frag.append(boardPicker(board));
  if (!data) { frag.append(h("div", { class: "empty glass" }, "Chargement des cours…")); return frag; }
  if (data.error) { frag.append(h("div", { class: "empty glass" }, "Les cours ne se sont pas chargés. Recharge la page.")); return frag; }
  const lesson = courseUi.lesson && allLessons(data).find(l => l.id === courseUi.lesson);
  if (lesson) { frag.append(lessonPage(board, data, lesson)); return frag; }
  courseUi.lesson = null;
  const firstTrack = data.tracks.find(t => lessonsOf(data, t).some(l => l.kind !== "planned"));
  const track = trackFr(data.tracks.find(t => t.id === courseUi.track) || firstTrack);
  frag.append(boardFacts(board), trackChips(board, data, track.id), h("section", { class: "cl-card cl-intro glass" },
    h("h3", {}, track.title), h("p", { class: "card__sub" }, track.blurb), timeline(board, data, track, null)));
  return frag;
}
