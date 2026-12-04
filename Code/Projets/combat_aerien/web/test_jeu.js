// Vérifie la logique du jeu du navigateur : node test_jeu.js
const assert = require("node:assert/strict");
const fs = require("node:fs");
const vm = require("node:vm");

const ctx = {};
vm.createContext(ctx);
vm.runInContext(fs.readFileSync(`${__dirname}/jeu.js`, "utf8") + ";this.J = JeuCombat;", ctx);
const J = ctx.J;
const rien = { x: 0, y: 0, a: false, b: false, c: false };
const avance = (j, e, secondes) => { for (let i = 0; i < secondes * 50; i++) J.tick(j, e, 0.02); };

let j = J.nouveau(7);
avance(j, { ...rien, x: 1 }, 2);
assert.equal(j.phase, J.ATTENTE);
assert.equal(j.px, 960, "l'avion s'arrête au bord");

J.tick(j, { ...rien, a: true }, 0.02);
assert.equal(j.phase, J.JEU);

// un ennemi arrive de l'horizon et un tir tenu finit par en abattre
avance(j, rien, 1.1);
assert.ok(J.etat(j).e.length >= 1 && J.etat(j).e[0][3] > 800);
j = J.nouveau(7);
J.tick(j, { ...rien, a: true }, 0.02);
const en = j.ennemis[0];
Object.assign(en, { actif: true, x: j.px - 14, y: j.py, z: 0.5, x0: j.px - 14, y0: j.py, ax: 0, ay: 0, vz: 0, recharge: 99 });
j.prochainEnnemi = 99;
for (let i = 0; i < 30 && en.actif; i++) J.tick(j, { ...rien, a: true }, 0.02);
assert.equal([en.actif, j.score, j.tues].join(), "false,100,1");

// la bombe détruit tout et ne se relance pas tant que B reste appuyé
Object.assign(j.ennemis[1], { actif: true, x: 500, y: 300, x0: 500, y0: 300, z: 0.9, vz: 0, ax: 0, ay: 0, recharge: 99 });
J.tick(j, { ...rien, b: true }, 0.02);
J.tick(j, { ...rien, b: true }, 0.02);
assert.equal([j.bombes, j.score, j.ennemis[1].actif].join(), "1,200,false");

// pause, puis trois chocs : fin de partie, et A ne relance pas tout de suite
J.tick(j, { ...rien, c: true }, 0.02);
assert.equal(j.phase, J.PAUSE);
J.tick(j, rien, 0.02);
J.tick(j, { ...rien, c: true }, 0.02);
assert.equal(j.phase, J.JEU);
for (let i = 0; i < 3; i++) {
  j.invulnerable = 0;
  Object.assign(j.ennemis[2], { actif: true, x: j.px, y: j.py, x0: j.px, y0: j.py, z: 0, vz: 0, ax: 0, ay: 0, recharge: 99 });
  J.tick(j, rien, 0.02);
}
assert.equal([j.phase, j.vies].join(), `${J.FIN},0`);
J.tick(j, { ...rien, a: true }, 0.02);
assert.equal(j.phase, J.FIN);
avance(j, rien, 1.3);
J.tick(j, { ...rien, a: true }, 0.02);
assert.equal([j.phase, j.score, j.record, j.vies].join(), `${J.JEU},0,500,3`);

console.log("ok jeu.js");
