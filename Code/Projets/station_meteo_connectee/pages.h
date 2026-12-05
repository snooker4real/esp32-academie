#pragma once
// Tableau de bord servi par la station. Il interroge api/mesures (chemin relatif, pour marcher aussi derrière le relais /meteo/ du homelab) toutes les 3 secondes.
static const char PAGE_TABLEAU[] PROGMEM = R"html(<!doctype html>
<html lang="fr"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Station météo</title>
<style>
:root{--fond:#0f172a;--carte:#1e293b;--texte:#e2e8f0;--doux:#94a3b8;--vert:#34d399;--orange:#f59e0b;--rouge:#f87171;--bleu:#38bdf8}
*{box-sizing:border-box}body{margin:0;font-family:system-ui,sans-serif;background:var(--fond);color:var(--texte);padding:20px}
h1{margin:0 0 4px;font-size:1.6rem}.etat{color:var(--doux);margin:0 0 20px;font-size:.9rem}
.grille{display:grid;grid-template-columns:repeat(auto-fit,minmax(160px,1fr));gap:14px}
.carte{background:var(--carte);border-radius:14px;padding:16px}.carte b{display:block;color:var(--doux);font-weight:500;font-size:.85rem}
.val{font-size:2rem;font-weight:700;margin:6px 0 2px}.sous{color:var(--doux);font-size:.85rem}
.icone{font-size:1.6rem;float:right}
.barre{height:8px;background:#334155;border-radius:4px;margin-top:8px;overflow:hidden}.barre i{display:block;height:100%;width:0;transition:width .6s}
details{margin-top:22px;background:var(--carte);border-radius:14px;padding:14px 16px}summary{cursor:pointer;font-weight:600}
.cal{display:grid;grid-template-columns:repeat(auto-fit,minmax(240px,1fr));gap:16px;margin-top:12px}
.cal p{margin:6px 0;color:var(--doux);font-size:.9rem}button{background:#334155;color:var(--texte);border:0;border-radius:8px;padding:8px 12px;margin:4px 6px 0 0;cursor:pointer;font:inherit}
button:hover{background:#475569}code{color:var(--bleu)}
</style></head><body>
<h1>Station météo</h1><p class="etat" id="etat">Connexion…</p>
<div class="grille">
 <div class="carte"><span class="icone">🌡️</span><b>Température</b><div class="val" id="t">--</div><div class="sous">°C · BME280</div></div>
 <div class="carte"><span class="icone">💧</span><b>Humidité</b><div class="val" id="h">--</div><div class="sous">% d'humidité de l'air</div></div>
 <div class="carte"><span class="icone" id="iLum">☀️</span><b>Lumière</b><div class="val" id="lum">--</div><div class="sous" id="lux">-- lux</div><div class="barre"><i id="bLum"></i></div></div>
 <div class="carte"><span class="icone" id="iPluie">🌂</span><b>Pluie</b><div class="val" id="pluie">--</div><div class="sous" id="pluieD">--</div><div class="barre"><i id="bPluie"></i></div></div>
 <div class="carte"><span class="icone" id="iVent">🍃</span><b>Vent</b><div class="val" id="vent">--</div><div class="sous" id="ventD">km/h</div></div>
 <div class="carte"><span class="icone">🧭</span><b>Pression</b><div class="val" id="pres">--</div><div class="sous" id="presD">hPa</div></div>
</div>
<details><summary>Calibration</summary><div class="cal">
 <div><b>Pluie</b><p>Plaque bien sèche, puis plaque franchement mouillée. Valeurs actuelles : sèche <code id="cSec">-</code>, mouillée <code id="cMou">-</code>.</p>
  <button onclick="capter('sec')">Capter « sèche »</button><button onclick="capter('mouille')">Capter « mouillée »</button></div>
 <div><b>Lumière</b><p>Capteur dans le noir, puis en pleine lumière. Valeurs actuelles : 0 % = <code id="cMin">-</code> lux, 100 % = <code id="cMax">-</code> lux.</p>
  <button onclick="capter('lux_min')">Capter « noir »</button><button onclick="capter('lux_max')">Capter « plein soleil »</button></div>
</div></details>
<script>
const $=id=>document.getElementById(id);
const couleur=(p,haut)=>p==null?'#475569':(haut?p>=70:p<30)?'var(--vert)':(p>=30&&p<70)?'var(--orange)':'var(--rouge)';
function barre(id,p,haut){$(id).style.width=(p??0)+'%';$(id).style.background=couleur(p,haut)}
function vent(k){if(k<1)return['Calme','🍃'];if(k<12)return['Brise légère','🌬️'];if(k<29)return['Vent modéré','🌬️'];if(k<50)return['Vent fort','💨'];return['Tempête','🌪️']}
function lumiere(p){if(p==null)return'☀️';if(p<5)return'🌙';if(p<40)return'☁️';if(p<75)return'⛅';return'☀️'}
async function rafraichir(){
 try{
  const m=await (await fetch('api/mesures')).json();
  $('t').textContent=m.temperature??'--';$('h').textContent=m.humidite??'--';
  $('lum').textContent=m.bh1750&&m.lumiere_pct!=null?m.lumiere_pct+' %':'--';
  $('lux').textContent=m.bh1750?m.lux+' lux':'BH1750 non détecté';$('iLum').textContent=lumiere(m.lumiere_pct);barre('bLum',m.lumiere_pct,true);
  $('pluie').textContent=m.pluie?'Il pleut':'Sec';$('iPluie').textContent=m.pluie?'🌧️':'🌂';
  $('pluieD').textContent=(m.pluie_pct??'--')+' % mouillé · brut '+m.pluie_brute;barre('bPluie',m.pluie_pct,false);
  $('pres').textContent=m.pression!=null?Math.round(m.pression):'--';$('presD').textContent=m.bme280?'hPa':'BME280 non détecté';
  const [mot,ic]=vent(m.vent_kmh);$('vent').textContent=m.vent_kmh;$('ventD').textContent='km/h · '+mot;$('iVent').textContent=ic;
  $('etat').textContent='Mis à jour à '+new Date().toLocaleTimeString('fr-FR')+' · allumée depuis '+Math.floor(m.depuis_s/60)+' min';
 }catch(e){$('etat').textContent='Station injoignable, nouvel essai…'}
}
async function calibration(r){const c=await r.json();$('cSec').textContent=c.sec;$('cMou').textContent=c.mouille;$('cMin').textContent=c.lux_min;$('cMax').textContent=c.lux_max}
async function capter(quoi){await calibration(await fetch('api/calibration',{method:'POST',body:new URLSearchParams({capture:quoi})}))}
fetch('api/calibration').then(calibration);rafraichir();setInterval(rafraichir,3000);
</script></body></html>)html";
