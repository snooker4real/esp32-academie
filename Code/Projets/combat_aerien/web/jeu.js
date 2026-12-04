"use strict";
// Même logique que jeu.h, pour le jeu qui tourne dans le navigateur (manette Bluetooth).
// Le plan de l'avion du joueur fait 1000 x 600 ; la profondeur z va de 0 (ton niveau) à 1 (l'horizon).
const JeuCombat = (() => {
  const L = 1000, H = 600, MAX_ENNEMIS = 8, MAX_TIRS = 12, MAX_TIRS_ENNEMIS = 10;
  const VIES_DEPART = 3, BOMBES_DEPART = 2, BOMBES_MAX = 3, TUES_PAR_BOMBE = 10;
  const ATTENTE = 0, JEU = 1, PAUSE = 2, FIN = 3;

  const borne = (v, a, b) => (v < a ? a : v > b ? b : v);
  const vide = () => ({ actif: false, x: 0, y: 0, z: 0, x0: 0, y0: 0, ax: 0, ay: 0, ph: 0, vz: 0, recharge: 0, vx: 0 });

  function nouveau(graine) {
    return {
      phase: ATTENTE, graine: graine >>> 0 || 1, px: L / 2, py: H - 150, invulnerable: 0, recharge: 0, temps: 0,
      prochainEnnemi: 0, delaiFin: 0, vies: VIES_DEPART, bombes: BOMBES_DEPART, score: 0, record: 0,
      tues: 0, touches: 0, bombesLancees: 0, aPrec: false, bPrec: false, cPrec: false,
      ennemis: Array.from({ length: MAX_ENNEMIS }, vide), tirs: Array.from({ length: MAX_TIRS }, vide),
      tirsEnnemis: Array.from({ length: MAX_TIRS_ENNEMIS }, vide),
    };
  }

  function alea(j, a, b) {
    let x = j.graine;
    x = (x ^ (x << 13)) >>> 0; x = (x ^ (x >>> 17)) >>> 0; x = (x ^ (x << 5)) >>> 0;
    j.graine = x;
    return a + ((b - a) * (x & 0xffff)) / 65535;
  }

  function nouvellePartie(j) {
    const { record, graine, aPrec, bPrec, cPrec } = j;
    Object.assign(j, nouveau(graine), { record, aPrec, bPrec, cPrec, phase: JEU, prochainEnnemi: 1 });
  }

  const libre = (tirs) => tirs.find((t) => !t.actif);
  const tir = (t, x, y, z, vx, vy, vz) => Object.assign(t, { actif: true, x, y, z, vx, vy, vz });

  function abattre(j, en) {
    en.actif = false;
    j.score += 100;
    j.tues++;
    if (j.score > j.record) j.record = j.score;
    if (j.tues % TUES_PAR_BOMBE === 0 && j.bombes < BOMBES_MAX) j.bombes++;
  }

  function toucher(j) {
    j.vies--;
    j.touches++;
    j.invulnerable = 1.5;
    if (j.vies <= 0) {
      j.phase = FIN;
      j.delaiFin = 1.2; // évite de relancer sans le vouloir en tirant encore
    }
  }

  function deplacer(j, e, dt) {
    j.px = borne(j.px + borne(e.x, -1, 1) * 420 * dt, 40, L - 40);
    j.py = borne(j.py + borne(e.y, -1, 1) * 420 * dt, 110, H - 40);
  }

  // e : { x, y } commande de -1 à 1, { a, b, c } boutons tenus (le jeu repère lui-même l'appui).
  function tick(j, e, dt) {
    const aF = e.a && !j.aPrec, bF = e.b && !j.bPrec, cF = e.c && !j.cPrec;
    j.aPrec = !!e.a; j.bPrec = !!e.b; j.cPrec = !!e.c;

    if (j.phase === ATTENTE) { deplacer(j, e, dt); if (aF) nouvellePartie(j); return; }
    if (j.phase === FIN) { j.delaiFin -= dt; if (aF && j.delaiFin <= 0) nouvellePartie(j); return; }
    if (j.phase === PAUSE) { if (cF) j.phase = JEU; return; }
    if (cF) { j.phase = PAUSE; return; }

    deplacer(j, e, dt);
    j.temps += dt;
    j.invulnerable = Math.max(0, j.invulnerable - dt);
    const dureeVol = Math.min(j.temps, 120); // la difficulté monte pendant 2 minutes puis se stabilise

    j.recharge -= dt;
    if (e.a && j.recharge <= 0) {
      j.recharge = 0.18;
      for (const cote of [-1, 1]) { const t = libre(j.tirs); if (t) tir(t, j.px + 14 * cote, j.py, 0, 0, 0, 1.5); }
    }

    if (bF && j.bombes > 0) {
      j.bombes--;
      j.bombesLancees++;
      for (const en of j.ennemis) if (en.actif) abattre(j, en);
      for (const t of j.tirsEnnemis) t.actif = false;
    }

    j.prochainEnnemi -= dt;
    if (j.prochainEnnemi <= 0) {
      j.prochainEnnemi = Math.max(0.6, 2.2 - dureeVol / 60);
      const en = j.ennemis.find((q) => !q.actif);
      if (en) {
        const x0 = alea(j, 180, L - 180), y0 = alea(j, 160, 480);
        const ax = alea(j, 50, 130), ay = alea(j, 20, 60), ph = alea(j, 0, 6);
        const vz = alea(j, 0.18, 0.26) + dureeVol / 600, recharge = alea(j, 0.8, 2.4);
        Object.assign(en, { actif: true, x: x0, y: y0, z: 1, x0, y0, ax, ay, ph, vz, recharge });
      }
    }

    for (const en of j.ennemis) {
      if (!en.actif) continue;
      en.z -= en.vz * dt;
      en.ph += dt * 1.3;
      en.x = en.x0 + en.ax * Math.sin(en.ph);
      en.y = en.y0 + en.ay * Math.sin(en.ph * 0.7 + 1);
      if (en.z <= 0) { // il arrive au niveau de l'avion : choc s'il est dessus, sinon il passe
        if (j.invulnerable <= 0 && Math.abs(en.x - j.px) < 45 && Math.abs(en.y - j.py) < 45) { abattre(j, en); toucher(j); }
        else if (en.z < -0.05) en.actif = false;
        continue;
      }
      en.recharge -= dt;
      if (en.recharge <= 0 && en.z > 0.25 && en.z < 0.9) {
        en.recharge = alea(j, 1.4, 3.2) - dureeVol / 120;
        const vz = 0.5 + dureeVol / 400, duree = en.z / vz; // le tir vise l'endroit où tu es maintenant
        const t = libre(j.tirsEnnemis);
        if (t) tir(t, en.x, en.y, en.z, (j.px - en.x) / duree, (j.py - en.y) / duree, -vz);
      }
    }

    for (const t of j.tirs) {
      if (!t.actif) continue;
      t.z += t.vz * dt;
      if (t.z > 1.05) t.actif = false;
      for (const en of j.ennemis)
        if (t.actif && en.actif && Math.abs(t.z - en.z) < 0.06 && Math.abs(t.x - en.x) < 36 && Math.abs(t.y - en.y) < 36) {
          t.actif = false;
          abattre(j, en);
        }
    }

    for (const t of j.tirsEnnemis) {
      if (!t.actif) continue;
      t.x += t.vx * dt; t.y += t.vy * dt; t.z += t.vz * dt;
      if (t.z > 0) continue;
      t.actif = false; // il arrive au niveau de l'avion
      if (j.invulnerable <= 0 && Math.abs(t.x - j.px) < 28 && Math.abs(t.y - j.py) < 28) toucher(j);
    }
  }

  // Même état que le JSON envoyé par l'ESP32 dans la version autonome : la page dessine pareil.
  function etat(j) {
    const m = Math.trunc, p = (t) => [m(t.x), m(t.y), m(t.z * 1000)];
    return {
      ph: j.phase, s: j.score, r: j.record, v: j.vies, b: j.bombes, i: j.invulnerable > 0 ? 1 : 0,
      k: j.tues, h: j.touches, l: j.bombesLancees, tm: m(j.temps), p: [m(j.px), m(j.py)],
      e: j.ennemis.flatMap((en, i) => (en.actif ? [[i, m(en.x), m(en.y), m(en.z * 1000)]] : [])),
      t: j.tirs.filter((t) => t.actif).map(p), f: j.tirsEnnemis.filter((t) => t.actif).map(p),
    };
  }

  return { nouveau, tick, etat, ATTENTE, JEU, PAUSE, FIN };
})();
