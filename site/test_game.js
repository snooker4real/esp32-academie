// Vérifie la logique pure du jeu (verdict de quiz, mélange des réponses, jour des quêtes) : node test_game.js
const assert = require("node:assert/strict");
const fs = require("node:fs");
const vm = require("node:vm");

const ctx = { console, state: { extra: {}, q: "" }, norm: s => s.toLowerCase().normalize("NFD").replace(/[\u0300-\u036f]/g, "") };
vm.createContext(ctx);
vm.runInContext(fs.readFileSync(`${__dirname}/game.js`, "utf8") + fs.readFileSync(`${__dirname}/cards.js`, "utf8") + fs.readFileSync(`${__dirname}/shop.js`, "utf8") + ";this.api={quizVerdict,quizItems,today,questState,cardQueue,projectMatches};", ctx);
const { quizVerdict, quizItems, today, questState, cardQueue, projectMatches } = ctx.api;

const base = { goal: 0, endless: false, recordBefore: 0, bossName: "Boss" };
let v = quizVerdict({ ...base, score: 4, total: 4 });
assert.deepEqual([v.title, v.stars, v.good, v.lose], ["Sans faute !", 3, true, false]);
v = quizVerdict({ ...base, score: 1, total: 4 });
assert.deepEqual([v.title, v.stars, v.good], ["Encore un effort", 0, false]);

v = quizVerdict({ ...base, goal: 7, score: 7, total: 9 });
assert.deepEqual([v.won, v.title, v.line, v.stars], [true, "Boss vaincu !", "Boss est à terre.", null]);
v = quizVerdict({ ...base, goal: 7, score: 2, total: 5 });
assert.deepEqual([v.won, v.lose, v.good], [false, true, false]);

v = quizVerdict({ ...base, endless: true, score: 12, total: 13, recordBefore: 10 });
assert.deepEqual([v.title, v.good, v.lose], ["Nouveau record !", true, false]);
v = quizVerdict({ ...base, endless: true, score: 2, total: 3, recordBefore: 10 });
assert.deepEqual([v.title, v.good, v.lose], ["Partie terminée", false, true]);

// le mélange garde la bonne réponse sur le bon texte
for (let i = 0; i < 50; i++) {
  const [q] = quizItems([{ q: "?", choices: ["a", "b", "c", "d"], answer: 2 }]);
  assert.equal(q.choices[q.answer], "c");
}

// le jour vient du serveur
ctx.state.extra.today = "2030-01-02";
assert.equal(today(), "2030-01-02");
const qs = questState({ need: 4 }, 9);
assert.deepEqual([qs.have, qs.done], [4, true]);
// cartes : les plus en retard d'abord, puis 15 nouvelles par jour au plus
const decks = [{ id: "a", title: "A", cards: Array.from({ length: 30 }, (_, i) => ({ id: `a-${i}` })) }, { id: "b", title: "B", cards: [{ id: "b-0" }] }];
const seen = { "a-5": { due: "2030-01-02", first: "2029-12-01" }, "a-7": { due: "2029-12-30", first: "2029-12-01" }, "a-9": { due: "2030-01-09", first: "2029-12-01" } };
let cq = cardQueue(decks, seen, "2030-01-02");
assert.deepEqual(cq.due.map(c => c.id), ["a-7", "a-5"]);
assert.equal(cq.fresh.length, 15);
assert.equal(cq.queue[2].id, "a-0");
const today5 = Object.fromEntries(Array.from({ length: 5 }, (_, i) => [`a-${20 + i}`, { due: "2030-01-03", first: "2030-01-02" }]));
assert.equal(cardQueue(decks, today5, "2030-01-02").fresh.length, 10);
assert.equal(JSON.stringify(cardQueue(decks, {}, "2030-01-02", "b").queue.map(c => [c.id, c.deck])), '[["b-0","B"]]');
// filtres projets : recherche accentuée, niveau, durée, soudure, impression 3D et achats listés
const project = { title: "Bras robotique", summary: "Servomoteurs", parts: ["Roulement 608ZZ"], level: 3, hours: 12, solder: "non", print3d: "oui", buy: [{ asin: "X" }] };
const noFilters = { level: "all", hours: "all", solder: "all", print3d: "all", buy: "all" };
assert.equal(projectMatches(project, noFilters, "roulement"), true);
assert.equal(projectMatches(project, { ...noFilters, level: "3", hours: "long", solder: "non", print3d: "oui", buy: "listed" }, ""), true);
assert.equal(projectMatches(project, { ...noFilters, level: "2" }, ""), false);
assert.equal(projectMatches(project, { ...noFilters, hours: "medium" }, ""), false);
assert.equal(projectMatches({ ...project, buy: undefined }, { ...noFilters, buy: "none" }, ""), true);
assert.equal(projectMatches(project, { ...noFilters, buy: "none" }, ""), false);
console.log("ok test_game.js");
