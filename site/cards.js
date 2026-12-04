/* ---------- cartes de révision : répétition espacée façon Anki (le serveur calcule la prochaine date) ---------- */

const NEW_PER_DAY = 15;
const CARD_XP = 5;
const PREDICT_XP = 40;
const GRADES = [["Encore", "Je ne savais pas : elle revient tout de suite"], ["Difficile", "Trouvé, mais avec peine"], ["Bien", "Trouvé"], ["Facile", "Trouvé sans réfléchir"]];

// Cartes en retard d'abord (la plus ancienne en tête), puis les nouvelles dans l'ordre du paquet, dans la limite du jour.
function cardQueue(decks, seen, day, deckId = null) {
  const all = decks.filter(d => !deckId || d.id === deckId).flatMap(d => d.cards.map(c => ({ ...c, deck: d.title })));
  const due = all.filter(c => seen[c.id] && seen[c.id].due <= day).sort((a, b) => seen[a.id].due.localeCompare(seen[b.id].due));
  const introduced = Object.values(seen).filter(s => s.first === day).length;
  const fresh = all.filter(c => !seen[c.id]).slice(0, Math.max(0, NEW_PER_DAY - introduced));
  return { due, fresh, queue: [...due, ...fresh] };
}

function deckStats(d) {
  const seen = state.extra.cards || {};
  const mine = d.cards.map(c => seen[c.id]).filter(Boolean);
  return { total: d.cards.length, seen: mine.length, solid: mine.filter(s => s.ivl >= 21).length };
}

function renderCards() {
  const decks = state.content.cards;
  const { due, fresh, queue } = cardQueue(decks, state.extra.cards || {}, today());
  const all = decks.reduce((s, d) => s + d.cards.length, 0);
  const seen = Object.keys(state.extra.cards || {}).length;
  const frag = document.createDocumentFragment();
  frag.append(
    h("div", { class: "greet" },
      h("h2", {}, "Cartes de révision"),
      h("p", {}, "Lis la question, réponds dans ta tête, retourne la carte, puis dis honnêtement si c'était facile. Une carte bien sue revient de moins en moins souvent ; une carte ratée revient vite.")),
    h("div", { class: "stack" },
      h("section", { class: "card glass today-cards" },
        h("p", { class: "today-cards__n" }, String(queue.length)),
        h("div", { class: "today-cards__body" },
          h("h3", {}, queue.length ? `carte${queue.length > 1 ? "s" : ""} pour aujourd'hui` : "Rien à réviser aujourd'hui"),
          h("p", { class: "card__sub" }, queue.length
            ? `${due.length} à revoir, ${fresh.length} nouvelle${fresh.length > 1 ? "s" : ""}. Compte 5 à 10 minutes.`
            : seen >= all ? "Tu as vu toutes les cartes. Les prochaines reviennent à leur date." : `Tu as découvert tes ${NEW_PER_DAY} nouvelles cartes du jour. Reviens demain.`),
          h("small", { class: "ch__note" }, `${seen} carte${seen > 1 ? "s" : ""} découverte${seen > 1 ? "s" : ""} sur ${all}. ${CARD_XP} XP par carte découverte.`)),
        queue.length > 0 && h("button", { class: "btn btn--primary", type: "button", onclick: () => startCards() }, "Réviser maintenant")),
      h("section", { class: "card glass" },
        h("h3", {}, "Les paquets"),
        h("p", { class: "card__sub" }, "Les bases de prépa d'abord, puis ce que la prépa idéalise : les composants réels, l'ESP32, l'atelier."),
        h("div", { class: "decks" }, decks.map(deckRow))),
      predictPanel()));
  return frag;
}

function deckRow(d) {
  const s = deckStats(d);
  const { queue } = cardQueue([d], state.extra.cards || {}, today());
  return h("article", { class: "deck" },
    h("div", { class: "deck__t" },
      h("strong", {}, d.title),
      h("small", {}, d.sub),
      h("div", { class: "meter", role: "img", "aria-label": `${s.seen} cartes vues sur ${s.total}` }, h("div", { class: "meter__fill", style: `width:${Math.round(100 * s.seen / s.total)}%` })),
      h("small", {}, `${s.seen}/${s.total} vues${s.solid ? `, ${s.solid} bien ancrée${s.solid > 1 ? "s" : ""}` : ""}`)),
    h("button", { class: "btn", type: "button", disabled: !queue.length, onclick: () => startCards(d.id) },
      queue.length ? `Réviser (${queue.length})` : "À jour"));
}

function predictPanel() {
  const list = state.chapters.filter(c => chapterContent(c.num).predict);
  const done = list.filter(c => state.extra.predict?.[c.num]?.meas != null).length;
  return h("section", { class: "card glass" },
    h("h3", {}, `Prédire puis mesurer : ${done} sur ${list.length}`),
    h("p", { class: "card__sub" }, `Tu calcules d'abord, sur papier. Puis tu mesures avec l'ESP32 et tu expliques l'écart. ${PREDICT_XP} XP par défi mesuré.`),
    h("ul", { class: "predicts" }, list.map(c => {
      const p = state.extra.predict?.[c.num];
      const tag = p?.meas != null ? ["badge badge--ok", "Mesuré"] : p ? ["badge badge--warn", "Prédit"] : ["badge", "À faire"];
      return h("li", {},
        h("button", { class: "link-btn predicts__go", type: "button", onclick: () => openPredict(c.num) },
          h("span", {}, h("strong", {}, `Ch${pad(c.num)}`), ` ${chapterContent(c.num).predict.ask}`)),
        h("span", { class: tag[0] }, tag[1]));
    })));
}

// Les schémas du chapitre se chargent après l'ouverture et décalent la page : on attend qu'ils aient leur taille pour défiler.
function openPredict(num) {
  openChapter(num);
  Promise.all([...dialog.querySelectorAll("img")].map(i => i.decode().catch(() => {})))
    .then(() => document.getElementById(`predict-${num}`)?.scrollIntoView({ block: "start" }));
}

function startCards(deckId = null) {
  const queue = [...cardQueue(state.content.cards, state.extra.cards || {}, today(), deckId).queue];
  const run = { queue, done: 0, flipped: false, busy: false };
  const body = h("div", { class: "play__body" });
  const deck = deckId && state.content.cards.find(d => d.id === deckId);
  const root = h("div", { class: "play" },
    h("div", { class: "dlg__head" }, h("div", { class: "play__title" }, h("h2", { id: "dlg-title" }, deck ? deck.title : "Révision du jour"), h("p", { class: "card__sub" }, "Espace pour retourner la carte, puis 1 à 4 pour répondre.")), closeBtn()),
    body);

  const draw = () => {
    const c = run.queue[0];
    if (!c) return end();
    const left = run.queue.length;
    const fb = h("p", { class: "ch__note", "aria-live": "polite" });
    const face = h("div", { class: `flash${run.flipped ? " flash--back" : ""}` },
      h("p", { class: "play__from" }, c.deck),
      h("h3", {}, c.q),
      run.flipped && h("p", { class: "flash__a" }, c.a),
      run.flipped && c.ch && h("button", { class: "link-btn", type: "button", onclick: () => openChapter(c.ch) }, `Voir le chapitre ${c.ch} : ${chapterTitle(c.ch)}`));
    const actions = run.flipped
      ? h("div", { class: "grades", role: "group", "aria-label": "Ta réponse était…" }, GRADES.map(([label, hint], g) =>
          h("button", { class: `grade grade--${g}`, type: "button", "data-g": g, title: hint, onclick: () => grade(c, g, fb) },
            h("span", { class: "pick__k" }, String(g + 1)), label)))
      : h("button", { class: "btn btn--primary flash__flip", type: "button", onclick: () => { run.flipped = true; draw(); } }, "Retourner la carte");
    body.replaceChildren(
      h("div", { class: "hud" },
        h("div", { class: "hud__row" }, h("span", { class: "hud__n" }, `${left} carte${left > 1 ? "s" : ""} restante${left > 1 ? "s" : ""}`), run.done > 0 && h("span", {}, `${run.done} faite${run.done > 1 ? "s" : ""}`)),
        h("div", { class: "meter" }, h("div", { class: "meter__fill", style: `width:${Math.round(100 * run.done / (run.done + left))}%` }))),
      face, actions, fb);
    (run.flipped ? actions.querySelector('[data-g="2"]') : actions).focus();
  };

  async function grade(c, g, fb) {
    if (run.busy) return;
    run.busy = true;
    body.querySelectorAll(".grade").forEach(b => { b.disabled = true; });
    const r = await saveExtra("cards", c.id, g, { silent: true });
    run.busy = false;
    if (r === false) {
      body.querySelectorAll(".grade").forEach(b => { b.disabled = false; });
      fb.textContent = "Réponse non enregistrée. Réessaie.";
      return;
    }
    run.queue.shift();
    if (g === 0) run.queue.push(c);
    else run.done++;
    run.flipped = false;
    draw();
  }

  const end = () => {
    if (run.done) { sfx("win"); confetti(60); }
    body.replaceChildren(h("div", { class: "result" },
      h("p", { class: "result__score" }, String(run.done)),
      h("h3", {}, run.done ? "Séance terminée" : "Rien à réviser"),
      h("p", { class: "card__sub" }, run.done ? `carte${run.done > 1 ? "s" : ""} révisée${run.done > 1 ? "s" : ""}. Les dates de retour sont enregistrées.` : "Toutes les cartes sont à jour."),
      h("div", { class: "result__btns" }, h("button", { class: "btn btn--primary", type: "button", onclick: () => dialog.close() }, "Fermer"))));
  };

  show(root);
  const onKey = e => {
    if (!root.isConnected) { dialog.removeEventListener("keydown", onKey); return; }
    const b = run.flipped && /^[1-4]$/.test(e.key) && body.querySelector(`.grade[data-g="${Number(e.key) - 1}"]`);
    if (b && !b.disabled) b.click();
  };
  dialog.addEventListener("keydown", onKey);
  draw();
}
