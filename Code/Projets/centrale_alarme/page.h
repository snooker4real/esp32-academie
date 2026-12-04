#pragma once

const char PAGE[] PROGMEM = R"HTML(<!doctype html>
<html lang="fr">
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Centrale d'alarme</title>
<style>
  :root { color-scheme: dark; --fond: #10141c; --carte: #1a2130; --texte: #e8edf5; --doux: #93a0b5; --etat: #3ecf8e; }
  body { margin: 0; padding: 24px 16px; background: var(--fond); color: var(--texte); font: 16px/1.5 system-ui, sans-serif; }
  main { max-width: 420px; margin: 0 auto; display: grid; gap: 16px; }
  h1 { margin: 0; font-size: 1rem; font-weight: 500; color: var(--doux); }
  #etat { margin: 0; font-size: 2.4rem; font-weight: 700; line-height: 1.1; color: var(--etat); }
  #detail { margin: 4px 0 0; min-height: 1.5em; color: var(--doux); }
  dl { margin: 0; padding: 16px; background: var(--carte); border-radius: 12px; display: grid; grid-template-columns: 1fr auto; gap: 8px 16px; }
  dt { color: var(--doux); } dd { margin: 0; font-variant-numeric: tabular-nums; }
  form { display: grid; gap: 8px; }
  label { color: var(--doux); }
  input, button { font: inherit; padding: 12px 14px; border-radius: 10px; border: 1px solid #33405a; background: var(--carte); color: var(--texte); min-height: 48px; }
  button { font-weight: 600; cursor: pointer; }
  button:focus-visible, input:focus-visible { outline: 3px solid #7fb4ff; outline-offset: 2px; }
  [hidden] { display: none; }
</style>
<main>
  <div>
    <h1>Centrale d'alarme</h1>
    <p id="etat" role="status">Connexion…</p>
    <p id="detail"></p>
  </div>
  <dl>
    <dt>Température</dt><dd id="temperature">–</dd>
    <dt>Humidité</dt><dd id="humidite">–</dd>
    <dt>Lumière</dt><dd id="lumiere">–</dd>
    <dt>Distance</dt><dd id="distance">–</dd>
    <dt>Mouvement</dt><dd id="mouvement">–</dd>
  </dl>
  <button id="armer" type="button" hidden>Armer l'alarme</button>
  <form id="desarmer" hidden>
    <label for="code">Code de l'alarme</label>
    <input id="code" type="password" inputmode="numeric" autocomplete="off" required>
    <button>Désarmer</button>
  </form>
  <p id="message" role="alert"></p>
</main>
<script>
  const $ = id => document.getElementById(id);
  const ETATS = {
    desarme: ['Désarmée', '#3ecf8e'], armement: ['Armement', '#f5a524'], arme: ['Armée', '#7fb4ff'],
    alerte: ['Tape le code', '#f5a524'], alarme: ['ALARME', '#ff5c5c'],
  };
  const valeur = (v, unite) => v === null ? '–' : `${v} ${unite}`;

  function afficher(e) {
    const [nom, couleur] = ETATS[e.etat];
    $('etat').textContent = nom;
    document.documentElement.style.setProperty('--etat', couleur);
    $('detail').textContent = e.bloque ? 'Trop de codes faux : saisie bloquée une minute.'
      : e.restant ? `Encore ${e.restant} s`
      : e.etat === 'alarme' ? `Déclenchée par : ${e.cause}` : '';
    $('temperature').textContent = valeur(e.temperature, '°C');
    $('humidite').textContent = valeur(e.humidite, '%');
    $('lumiere').textContent = valeur(e.lumiere, '%');
    $('distance').textContent = e.distance === null ? 'rien devant' : `${e.distance} cm`;
    $('mouvement').textContent = e.mouvement ? 'oui' : 'non';
    $('armer').hidden = e.etat !== 'desarme';
    $('desarmer').hidden = e.etat === 'desarme';
  }

  async function appeler(chemin, corps) {
    try {
      const r = await fetch(chemin, corps && { method: 'POST', body: corps });
      if (r.status === 403) { $('message').textContent = 'Code refusé.'; return; }
      afficher(await r.json());
      if (corps) $('message').textContent = '';
    } catch (erreur) {
      $('etat').textContent = 'Centrale injoignable';
    }
  }

  $('armer').onclick = () => appeler('/armer', new URLSearchParams());
  $('desarmer').onsubmit = evenement => {
    evenement.preventDefault();
    appeler('/desarmer', new URLSearchParams({ code: $('code').value }));
    $('code').value = '';
  };
  setInterval(() => appeler('/etat'), 1000);
  appeler('/etat');
</script>
</html>
)HTML";
