/* ---------- actions ---------- */

const LOCAL = ["127.0.0.1", "localhost"].includes(location.hostname);

function openResource(kind, num) { post("/api/open", { kind, chapter: num }); }

let toastTimer;
function toast(msg, win = false, badge = null) {
  const el = document.getElementById("toast");
  el.replaceChildren(...(badge ? [badgeImg(badge)] : []), msg);
  el.classList.toggle("toast--win", win);
  el.classList.toggle("toast--badge", !!badge);
  el.classList.add("show");
  clearTimeout(toastTimer);
  toastTimer = setTimeout(() => el.classList.remove("show"), win ? 5500 : 2600);
}

const syncMsg = data => data.synced_at
  ? `Synchronisé avec Obsidian à ${data.synced_at.slice(11)}.`
  : "Enregistré, mais la synchro Obsidian a échoué.";

async function setStatus(num, status) {
  const was = game();
  const before = state.progress[num];
  state.progress[num] = status;
  const fid = document.activeElement?.dataset?.fid;
  syncSegs();
  render(fid);
  try {
    const res = await post("/api/progress", { chapter: num, status });
    if (!res.ok) throw new Error();
    const data = await res.json();
    state.progress = data.progress;
    state.extra = data.extra;
    const r = reward(was, game());
    announce(r, `Ch${pad(num)} : ${STATUS[status]}.${r.text ? "" : ` ${syncMsg(data)}`}`);
    if (status === "done" && was.stats.done < game().stats.done) { sfx("win"); confetti(70); }
  } catch {
    state.progress[num] = before;
    toast("Échec de l'enregistrement. Le serveur local tourne-t-il ?");
  }
  syncSegs();
  render(fid);
}

async function setProjectStatus(id, status) {
  const fid = document.activeElement?.dataset?.fid;
  const ok = await saveExtra("projects", id, status, {});
  syncSegs();
  if (ok) render(fid);
}

async function saveExtra(section, key, value, { silent = false, rerender = false } = {}) {
  const was = game();
  try {
    const res = await post("/api/extra", { section, key, value });
    if (!res.ok) throw new Error();
    const data = await res.json();
    state.extra = data.extra;
    const r = reward(was, game());
    if (r.text) announce(r);
    else if (!silent || !data.synced_at) toast(syncMsg(data));
    if (rerender) render();
    return r;
  } catch {
    toast("Échec de l'enregistrement. Le serveur local tourne-t-il ?");
    return false;
  }
}

/* ---------- transitions, reprises du site Sorvo (demo.codeandchill.store/sorvo) ----------
   Courbes : expo.out pour entrer, ease-in pour sortir, ease-in-out pour le thème. Rien ne bouge si le système demande moins d'animations. */

const EXPO_OUT = "cubic-bezier(.16, 1, .3, 1)";
const POWER3_OUT = "cubic-bezier(.215, .61, .355, 1)";
const calm = () => matchMedia("(prefers-reduced-motion: reduce)").matches;
const slide = (el, from, to, opts) => el.animate([from, to], opts);
const FADE_UP = [{ opacity: 0, transform: "translateY(8px)" }, { opacity: 1, transform: "none" }];

// Changement de thème : un disque grandit depuis le bouton cliqué (View Transitions, 450 ms).
function revealTheme(apply, origin) {
  if (!document.startViewTransition || calm()) return apply();
  const r = origin.getBoundingClientRect(), x = r.left + r.width / 2, y = r.top + r.height / 2;
  const radius = Math.hypot(Math.max(x, innerWidth - x), Math.max(y, innerHeight - y));
  document.startViewTransition(apply).ready.then(() => document.documentElement.animate(
    { clipPath: [`circle(0px at ${x}px ${y}px)`, `circle(${radius}px at ${x}px ${y}px)`] },
    { duration: 450, easing: "cubic-bezier(.65, 0, .35, 1)", pseudoElement: "::view-transition-new(root)" })).catch(() => {});
}

// Contenu d'une page : la page glisse dans le sens de la navigation, puis ses blocs montent l'un après l'autre.
function enterView(view, dir, delay = 0) {
  slide(view, { opacity: 0, transform: `translateX(${dir * 24}px)` }, { opacity: 1, transform: "none" }, { duration: 500, delay, easing: EXPO_OUT, fill: "backwards" });
  [...view.children].slice(0, 8).forEach((el, i) =>
    slide(el, ...FADE_UP, { duration: 450, delay: delay + 80 + i * 40, easing: POWER3_OUT, fill: "backwards" }));
}

// Au chargement : le rail glisse (ou monte, sur téléphone), ses icônes se suivent, la barre du haut descend.
function intro() {
  if (calm()) return;
  const phone = matchMedia("(max-width: 760px)").matches, rail = document.querySelector(".rail");
  slide(rail, phone ? { transform: "translateY(100px)" } : { opacity: 0, transform: "translateX(-24px)" }, { opacity: 1, transform: "none" }, { duration: 800, easing: EXPO_OUT });
  rail.querySelectorAll(".rail__brand, .rail__link, .rail__plus, .rail__foot > *").forEach((el, i) =>
    slide(el, { opacity: 0, transform: "translateX(-12px)" }, { opacity: 1, transform: "none" }, { duration: 500, delay: 200 + i * 25, easing: POWER3_OUT, fill: "backwards" }));
  slide(document.querySelector(".topbar"), { opacity: 0, transform: "translateY(-16px)" }, { opacity: 1, transform: "none" }, { duration: 600, delay: 120, easing: EXPO_OUT, fill: "backwards" });
  enterView(document.getElementById("view"), 1, 200);
}

const ROUTES = Object.keys(VIEWS);
let shownRoute = null, navToken = 0;

async function go() {
  const to = route(), from = shownRoute, view = document.getElementById("view"), token = ++navToken;
  shownRoute = to;
  view.getAnimations({ subtree: true }).forEach(a => a.cancel());
  if (from === null || from === to || calm()) { render(); window.scrollTo({ top: 0 }); return; }
  const dir = Math.sign(ROUTES.indexOf(to) - ROUTES.indexOf(from));
  const out = slide(view, { opacity: 1, transform: "none" }, { opacity: 0, transform: `translateX(${-dir * 24}px)` }, { duration: 200, easing: "cubic-bezier(.55, 0, 1, .45)", fill: "forwards" });
  // Le délai de repli évite qu'une page masquée (onglet en arrière-plan) reste bloquée sur l'ancienne vue : le navigateur n'y fait pas avancer les animations.
  try { await Promise.race([out.finished, new Promise(done => setTimeout(done, 400))]); } catch { return; } // une navigation plus récente a pris la main
  if (token !== navToken) return;
  render();
  window.scrollTo({ top: 0 });
  out.cancel();
  enterView(view, dir);
}

// Pastille du rail : l'anneau de la page active glisse d'une icône à l'autre au lieu de sauter.
function setupRailPill(nav) {
  const pill = h("i", { class: "rail__pill", "aria-hidden": "true" });
  nav.append(pill);
  nav.classList.add("rail--pill");
  let placed = false;
  window.placeRailPill = (glide = true) => {
    // offsetLeft/Top ignorent les transformations en cours (survol, entrée du rail) que getBoundingClientRect, lui, compterait.
    const tile = nav.querySelector('.rail__link[aria-current="page"] .art');
    let x = 0, y = 0, n = tile;
    for (; n && n !== nav; n = n.offsetParent) { x += n.offsetLeft; y += n.offsetTop; }
    if (!n) { pill.style.opacity = "0"; return; } // page rangée dans « Plus » (masquée) : la case « Plus » porte déjà l'anneau
    pill.classList.toggle("rail__pill--glide", glide && placed && !calm());
    Object.assign(pill.style, { opacity: "1", width: `${tile.offsetWidth}px`, height: `${tile.offsetHeight}px`, borderRadius: getComputedStyle(tile).borderRadius,
      transform: `translate(${x}px, ${y}px)` });
    placed = true;
  };
  new ResizeObserver(() => window.placeRailPill(false)).observe(nav);
  document.fonts?.ready.then(() => window.placeRailPill(false));
}

/* ---------- rendu global ---------- */

function route() {
  const key = location.hash.replace(/^#\/?/, "");
  return key in VIEWS ? key : "";
}

function render(focusId) {
  const key = route();
  document.getElementById("view-title").textContent = VIEWS[key].title;
  document.title = `${VIEWS[key].title} · ESP32 Académie`;

  document.querySelectorAll(".rail__link").forEach(a => {
    if (a.dataset.view === key) a.setAttribute("aria-current", "page"); else a.removeAttribute("aria-current");
  });
  document.getElementById("rail-plus")?.classList.toggle("is-active", !!VIEWS[key].more);
  window.closeRailMore?.();
  window.placeRailPill?.();

  const views = { "": renderHome, chapitres: renderChapters, cours: renderCourses, projets: renderProjects, panier: renderCart, broches: renderPins, arene: renderArene, cartes: renderCards, succes: renderSucces, docs: renderDocs };
  paintXp();
  document.getElementById("view").replaceChildren(views[key]());
  if (focusId) document.querySelector(`[data-fid="${focusId}"]`)?.focus();
}

// Mobile : la barre du haut se cache quand on descend et revient quand on remonte (elle prend 180 px d'écran).
function setupScrollChrome() {
  const bar = document.querySelector(".topbar");
  const phone = matchMedia("(max-width: 760px)");
  let last = scrollY;
  addEventListener("scroll", () => {
    const delta = scrollY - last;
    if (Math.abs(delta) < 8) return;
    last = scrollY;
    bar.classList.toggle("topbar--away", phone.matches && delta > 0 && scrollY > 120 && !bar.contains(document.activeElement));
  }, { passive: true });
  bar.addEventListener("focusin", () => bar.classList.remove("topbar--away"));
}

function setupChrome() {
  setupScrollChrome();
  document.getElementById("brand").innerHTML = art("brand");
  document.getElementById("search-icon").innerHTML = icon("search", "icon--sm");
  document.getElementById("btn-pdf").innerHTML = `${art("tutoriel-pdf", "btn__art")}Tutoriel PDF`;
  document.getElementById("btn-pdf").onclick = () => LOCAL ? post("/api/open", { kind: "pdf" }) : window.open("/freenove/C/C_Tutorial.pdf", "_blank");

  const rail = document.getElementById("rail-items");
  const nav = rail.closest(".rail");
  const more = h("div", { class: "rail__more", id: "rail-more" });
  for (const [key, v] of Object.entries(VIEWS)) {
    (v.more ? more : rail).append(h("a", {
      class: "rail__link", href: `#/${key}`, "data-view": key, "aria-label": v.title, title: v.title,
      html: `${art(v.art)}<span class="rail__label" aria-hidden="true">${v.label}</span>`,
    }));
  }
  const plus = h("button", {
    class: "rail__plus", type: "button", id: "rail-plus", "aria-label": "Plus de pages", "aria-expanded": "false", "aria-controls": "rail-more",
    html: `<span class="rail__plus-tile">${icon("dots")}</span><span class="rail__label" aria-hidden="true">Plus</span>`,
  });
  rail.append(more, plus);
  setupRailPill(nav);
  const setMore = open => {
    nav.classList.toggle("rail--more-open", open);
    plus.setAttribute("aria-expanded", String(open));
    if (open && !calm()) [...more.children].forEach((el, i) => slide(el, ...FADE_UP, { duration: 450, delay: 80 + i * 40, easing: POWER3_OUT, fill: "backwards" }));
  };
  plus.onclick = () => setMore(!nav.classList.contains("rail--more-open"));
  document.addEventListener("click", e => { if (!nav.contains(e.target)) setMore(false); });
  document.addEventListener("keydown", e => { if (e.key === "Escape" && nav.classList.contains("rail--more-open")) { setMore(false); plus.focus(); } });
  window.closeRailMore = () => setMore(false);

  const themeBtns = document.querySelectorAll("#theme-btn, #theme-btn-2");
  const paintTheme = () => {
    const dark = document.documentElement.dataset.theme === "dark";
    themeBtns.forEach(b => {
      b.innerHTML = art(dark ? "sun" : "moon");
      b.setAttribute("aria-label", dark ? "Passer au thème clair" : "Passer au thème sombre");
    });
  };
  themeBtns.forEach(b => b.onclick = () => {
    const next = document.documentElement.dataset.theme === "dark" ? "light" : "dark";
    try { localStorage.setItem("esp32-theme", next); } catch (e) {}
    revealTheme(() => { document.documentElement.dataset.theme = next; paintTheme(); }, b);
  });
  paintTheme();

  document.getElementById("search").addEventListener("input", e => {
    state.q = e.target.value.trim();
    if (route() === "" || route() === "broches") location.hash = "#/chapitres";
    else render();
  });
  window.addEventListener("hashchange", go);
}

async function main() {
  // Session d'abord : sans elle (ou mot de passe initial non changé), direction /login.
  try {
    const me = await fetch("/api/me");
    if (!me.ok) { location.replace("/login"); return; }
    const data = await me.json();
    if (data.must_change_password) { location.replace("/login"); return; }
    window.__csrfToken = data.csrf_token;
  } catch { location.replace("/login"); return; }
  setupChrome();
  const logoutBtn = document.getElementById("logout-btn");
  if (logoutBtn) {
    logoutBtn.innerHTML = icon("lock");
    logoutBtn.onclick = async () => { await post("/api/logout", {}); location.replace("/login"); };
  }
  try {
    const get = url => fetch(url).then(r => { if (!r.ok) throw new Error(url); return r.json(); });
    const [chapters, st, content] = await Promise.all([
      get("/api/chapters"), get("/api/state"), get("/api/content"),
    ]);
    state.chapters = chapters;
    state.progress = st.progress;
    state.extra = st.extra;
    state.content = content;
  } catch {
    document.getElementById("view").replaceChildren(h("div", { class: "empty glass" },
      "Le serveur local ne répond pas, ou un fichier de données est abîmé. Regarde /tmp/esp32-site.log puis recharge la page."));
    return;
  }
  shownRoute = route();
  render();
  intro();
  fetch("/api/docs").then(r => r.json()).then(d => { state.docs = d; if (route() === "docs") render(); });
}

main();
