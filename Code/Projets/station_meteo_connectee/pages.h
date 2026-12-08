#pragma once
// Tableau de bord servi par la station. Il interroge api/mesures (chemin relatif, pour marcher aussi derrière le relais /meteo/ du homelab) toutes les 3 secondes.
static const char PAGE_TABLEAU[] PROGMEM = R"html(<!doctype html>
<html lang="fr"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1,viewport-fit=cover">
<title>Station météo</title>
<meta name="theme-color" content="#0b1530"><meta name="apple-mobile-web-app-capable" content="yes"><meta name="apple-mobile-web-app-status-bar-style" content="black-translucent"><meta name="apple-mobile-web-app-title" content="Météo">
<link rel="icon" href="img/icone-180.png"><link rel="apple-touch-icon" href="img/icone-180.png">
<style>
:root{--texte:#f6f8ff;--doux:rgba(246,248,255,.74);--ambre:#ffc66b;--eau:#8fd8ff;--vert:#7ef0bf;--verre:rgba(14,24,52,.30)}
*{box-sizing:border-box;margin:0;padding:0}
html{-webkit-font-smoothing:antialiased;background:#0b1530}
body{font-family:ui-rounded,"SF Pro Rounded",system-ui,sans-serif;color:var(--texte);min-height:100vh;min-height:100dvh;padding:max(20px,env(safe-area-inset-top)) 16px max(28px,env(safe-area-inset-bottom))}
/* dégradés seuls quand les photos ne sont pas servies (accès direct à l'ESP32) */
.ciel{position:fixed;inset:0;z-index:-1;opacity:0;transition:opacity 1.2s ease;background-size:cover;background-position:center 70%}
.ciel.vu{opacity:1}
.ciel::after{content:"";position:absolute;inset:0;background:linear-gradient(180deg,rgba(6,12,32,.28),rgba(6,12,32,.12) 40%,rgba(6,12,32,.55))}
#c-nuit{background-image:url(img/nuit.webp),linear-gradient(180deg,#0a1033,#27306b 70%,#4a3f6e)}
#c-soleil{background-image:url(img/soleil.webp),linear-gradient(180deg,#0b4fa8,#3d94e0 65%,#ffd59a)}
#c-nuages{background-image:url(img/nuages.webp),linear-gradient(180deg,#34465f,#7d8da3 65%,#b9bcc4)}
#c-pluie{background-image:url(img/pluie.webp),linear-gradient(180deg,#0d2530,#25505c 65%,#17333b)}
main{max-width:1040px;margin:0 auto;display:grid;gap:14px;grid-template-columns:repeat(2,minmax(0,1fr))}
.verre{position:relative;background:var(--verre);-webkit-backdrop-filter:blur(22px) saturate(170%);backdrop-filter:blur(22px) saturate(170%);border-radius:28px;box-shadow:inset 0 1px 0 rgba(255,255,255,.38),inset 0 0 0 1px rgba(255,255,255,.13),0 2px 6px rgba(0,0,0,.14),0 18px 40px -12px rgba(0,0,0,.42)}
.verre::before{content:"";position:absolute;inset:0;border-radius:inherit;background:linear-gradient(145deg,rgba(255,255,255,.17),rgba(255,255,255,0) 42%);pointer-events:none}
header{grid-column:1/-1;display:flex;align-items:center;gap:12px;padding:0 4px}
header img{width:44px;height:44px;border-radius:12px;box-shadow:0 0 0 1px rgba(255,255,255,.18),0 6px 16px rgba(0,0,0,.35)}
h1{font-size:1.15rem;font-weight:600;flex:1;text-shadow:0 1px 8px rgba(0,0,0,.5)}
.etat{display:flex;align-items:center;gap:8px;font-size:.8rem;padding:8px 13px;border-radius:99px}
.etat i{width:8px;height:8px;border-radius:50%;background:var(--vert);box-shadow:0 0 10px var(--vert);flex:none}
.etat.hs i{background:var(--ambre);box-shadow:0 0 10px var(--ambre)}
.hero{grid-column:1/-1;padding:26px 24px 18px;overflow:hidden}
.temp{display:flex;align-items:flex-start;line-height:.9;font-variant-numeric:tabular-nums}
.temp b{font-size:clamp(6.2rem,31vw,11rem);font-weight:200;letter-spacing:-.045em}
.temp span{font-size:clamp(2rem,8vw,3.2rem);font-weight:300;color:var(--ambre);margin:.2em 0 0 .12em}
h2{font-size:clamp(1.45rem,5.6vw,2.1rem);font-weight:600;line-height:1.15;margin-top:12px;text-wrap:balance}
.conseil{color:var(--doux);margin-top:6px;line-height:1.45;text-wrap:pretty}
.courbe{margin-top:20px}.courbe svg{display:block;width:100%;height:96px;overflow:visible}
.legende{display:flex;justify-content:space-between;gap:10px;font-size:.78rem;color:var(--doux);margin-top:8px;font-variant-numeric:tabular-nums}
.tuile{padding:18px;min-width:0;display:flex;flex-direction:column;gap:10px}
.large{grid-column:1/-1}
h3{display:flex;align-items:center;gap:8px;font-size:.9rem;font-weight:500;color:var(--doux)}
svg.ic{width:20px;height:20px;fill:none;stroke:currentColor;stroke-width:1.8;stroke-linecap:round;stroke-linejoin:round;flex:none}
.val{font-size:2.35rem;font-weight:300;line-height:1;font-variant-numeric:tabular-nums}.val small{font-size:1rem;color:var(--doux);margin-left:4px;font-weight:400}
.sous{font-size:.82rem;color:var(--doux);line-height:1.4;font-variant-numeric:tabular-nums}
.jauge{height:8px;border-radius:99px;background:rgba(255,255,255,.16);overflow:hidden;margin-top:auto}
.jauge i{display:block;height:100%;width:100%;border-radius:99px;transform-origin:left;transform:scaleX(0);transition:transform .7s cubic-bezier(.2,0,0,1)}
details{grid-column:1/-1}
summary{display:flex;align-items:center;gap:10px;padding:18px;cursor:pointer;font-weight:500;list-style:none;border-radius:28px;position:relative;z-index:1}
summary::-webkit-details-marker{display:none}
.cal{display:grid;grid-template-columns:repeat(auto-fit,minmax(240px,1fr));gap:20px;padding:0 18px 20px}
.cal p{margin:6px 0 10px;font-size:.88rem;color:var(--doux);line-height:1.5}
code{font:inherit;color:var(--eau);font-variant-numeric:tabular-nums}
button{font:inherit;font-size:.9rem;color:var(--texte);background:rgba(255,255,255,.14);border:0;border-radius:99px;min-height:44px;padding:0 18px;margin:0 8px 8px 0;cursor:pointer;box-shadow:inset 0 1px 0 rgba(255,255,255,.3);transition:scale .15s,background-color .15s;position:relative;z-index:1}
button:hover{background:rgba(255,255,255,.24)}button:active{scale:.96}
:focus-visible{outline:2px solid var(--ambre);outline-offset:3px}
#retour{font-size:.85rem;color:var(--vert);min-height:1.3em}
.gouttes{position:absolute;inset:0;pointer-events:none;border-radius:inherit;overflow:hidden}
.gouttes i{position:absolute;border-radius:50% 50% 52% 48%/42% 42% 58% 58%;background:radial-gradient(circle at 35% 28%,rgba(255,255,255,.95) 0 9%,rgba(255,255,255,.12) 28%,rgba(4,16,30,.22) 62%,rgba(255,255,255,.55));box-shadow:0 3px 4px rgba(0,0,0,.28)}
.gouttes i.coule{animation:coule linear infinite}
@keyframes coule{0%{transform:translateY(-40px);opacity:0}12%,80%{opacity:1}100%{transform:translateY(360px);opacity:0}}
@media(min-width:820px){main{grid-template-columns:repeat(4,minmax(0,1fr))}.hero{grid-column:span 2;grid-row:span 2;display:flex;flex-direction:column;justify-content:space-between}.large{grid-column:span 2}body{padding-top:36px}}
@media(prefers-reduced-motion:reduce){.ciel,.jauge i,button{transition:none}.gouttes i.coule{animation:none}}
@media(prefers-reduced-transparency:reduce){.verre{background:rgba(14,24,52,.72)}}
</style></head><body>
<div class="ciel" id="c-nuit"></div><div class="ciel" id="c-soleil"></div><div class="ciel" id="c-nuages"></div><div class="ciel" id="c-pluie"></div>
<svg width="0" height="0" style="position:absolute">
 <symbol id="i-goutte" viewBox="0 0 24 24"><path d="M12 3s6.500 7 6.500 11.500a6.500 6.500 0 0 1-13 0C5.500 10 12 3 12 3z"/></symbol>
 <symbol id="i-pluie" viewBox="0 0 24 24"><path d="M7 15a4.500 4.500 0 1 1 .8-8.900 5.500 5.500 0 0 1 10.600 1.700A3.700 3.700 0 0 1 17.500 15M8 18l-1 2.500M12.500 18l-1 2.500M17 18l-1 2.500"/></symbol>
 <symbol id="i-soleil" viewBox="0 0 24 24"><circle cx="12" cy="12" r="4"/><path d="M12 2.500v2M12 19.500v2M2.500 12h2M19.500 12h2M5.300 5.300l1.400 1.400M17.300 17.300l1.400 1.400M5.300 18.700l1.400-1.400M17.300 6.700l1.400-1.400"/></symbol>
 <symbol id="i-vent" viewBox="0 0 24 24"><path d="M3 8h10a2.500 2.500 0 1 0-2.500-2.500M3 12h15a2.500 2.500 0 1 1-2.500 2.500M3 16h7a2.500 2.500 0 1 1-2.500 2.500"/></symbol>
 <symbol id="i-pression" viewBox="0 0 24 24"><path d="M4 18a9 9 0 1 1 16 0M12 14l4-4"/><circle cx="12" cy="14" r="1"/></symbol>
 <symbol id="i-reglages" viewBox="0 0 24 24"><path d="M4 7h9M17 7h3M4 17h3M11 17h9"/><circle cx="15" cy="7" r="2"/><circle cx="9" cy="17" r="2"/></symbol>
</svg>
<main>
 <header><img src="img/icone-180.png" alt="" onerror="this.remove()"><h1>Station météo</h1><p class="verre etat" id="etat" role="status"><i></i><span id="etatT">Connexion…</span></p></header>
 <section class="verre hero">
  <div><div class="temp"><b id="t">--</b><span>°C</span></div><h2 id="phrase">Lecture du ciel…</h2><p class="conseil" id="conseil"></p></div>
  <div class="courbe" id="courbe" hidden><svg id="trace" viewBox="0 0 600 96" preserveAspectRatio="none" role="img" aria-label="Courbe de température"></svg><div class="legende"><span id="depuis"></span><span id="bornes"></span><span>maintenant</span></div></div>
  <div class="gouttes" data-n="14"></div>
 </section>
 <section class="verre tuile large"><h3><svg class="ic"><use href="#i-pluie"/></svg>Pluie</h3><div class="val" id="pluie">--</div><div class="jauge"><i id="bPluie" style="background:var(--eau)"></i></div><p class="sous" id="pluieD">--</p><div class="gouttes" data-n="9"></div></section>
 <section class="verre tuile"><h3><svg class="ic"><use href="#i-goutte"/></svg>Humidité</h3><div class="val"><span id="h">--</span><small>%</small></div><div class="jauge"><i id="bHum" style="background:var(--eau)"></i></div><p class="sous" id="hD">de l'air</p></section>
 <section class="verre tuile"><h3><svg class="ic"><use href="#i-soleil"/></svg>Lumière</h3><div class="val"><span id="lum">--</span><small>%</small></div><div class="jauge"><i id="bLum" style="background:var(--ambre)"></i></div><p class="sous" id="lux">-- lux</p></section>
 <section class="verre tuile large"><h3><svg class="ic"><use href="#i-pression"/></svg>Pression</h3><div class="val"><span id="pres">--</span><small>hPa</small></div><p class="sous" id="presD">--</p></section>
 <section class="verre tuile large"><h3><svg class="ic"><use href="#i-vent"/></svg>Vent</h3><div class="val"><span id="vent">--</span><small>km/h</small></div><p class="sous" id="ventD">--</p></section>
 <details class="verre"><summary><svg class="ic"><use href="#i-reglages"/></svg>Calibrer les capteurs</summary><div class="cal">
  <div><h3>Pluie</h3><p>Plaque bien sèche, puis franchement mouillée. Sèche : <code id="cSec">-</code>, mouillée : <code id="cMou">-</code>.</p><button data-c="sec">Capter « sèche »</button><button data-c="mouille">Capter « mouillée »</button></div>
  <div><h3>Lumière</h3><p>Dans le noir, puis en pleine lumière. 0 % = <code id="cMin">-</code> lux, 100 % = <code id="cMax">-</code> lux.</p><button data-c="lux_min">Capter « noir »</button><button data-c="lux_max">Capter « plein soleil »</button></div>
  <p id="retour" role="status"></p>
 </div></details>
</main>
<script>
const $=id=>document.getElementById(id);
const fr=(v,d=0)=>v==null?'--':v.toLocaleString('fr-FR',{minimumFractionDigits:d,maximumFractionDigits:d});
function scene(m,heure){
 if(m.pluie)return'pluie';
 if(!m.bh1750||m.lux==null)return heure>=8&&heure<18?'nuages':'nuit';
 return m.lux<10?'nuit':m.lux<10000?'nuages':'soleil';
}
function recit(m,ciel){
 const t=m.temperature,a=t==null?null:t<=2?0:t<10?1:t<18?2:t<26?3:4;
 const nom={nuit:'Nuit',soleil:'Grand jour',nuages:'Ciel voilé',pluie:'Il pleut'}[ciel];
 const adj={nuit:['glaciale','fraîche','douce','tiède','chaude'],autre:['glacial','frais','doux','agréable','chaud']};
 let phrase=nom;
 if(ciel==='pluie')phrase+=a==null?' dehors':' et il fait '+adj.autre[a];
 else if(a!=null)phrase+=ciel==='nuit'?' '+adj.nuit[a]:' et temps '+adj.autre[a];
 const conseil=t!=null&&t<=2?'Risque de gel : protège les plantes fragiles.':ciel==='pluie'?'Prends un parapluie avant de sortir.':t>=28?'Pense à boire et à fermer les volets.':m.humidite>=85?'Pas de pluie, mais l\'air est très humide.':'Pas de pluie sur la plaque.';
 return{phrase:phrase+'.',conseil};
}
function ventMot(k){return k<1?'Calme':k<12?'Brise légère':k<29?'Vent modéré':k<50?'Vent fort':'Tempête'}
function mouiller(oui){
 document.querySelectorAll('.gouttes').forEach(g=>{
  if(!oui){g.replaceChildren();return}
  if(g.childElementCount)return;
  for(let k=0;k<+g.dataset.n;k++){const i=document.createElement('i'),d=5+Math.random()**2*13,glisse=k%4===0;
   i.style.cssText=`width:${d}px;height:${d*1.15}px;left:${Math.random()*96}%;top:${glisse?0:45+Math.random()*50}%`+(glisse?`;animation-duration:${6+Math.random()*7}s;animation-delay:-${Math.random()*9}s`:'');
   if(glisse)i.className='coule';g.append(i)}
 });
}
const jauge=(id,p)=>$(id).style.transform=`scaleX(${Math.min(100,Math.max(0,p??0))/100})`;
function afficher(m){
 const ciel=scene(m,new Date().getHours()),r=recit(m,ciel);
 document.querySelectorAll('.ciel').forEach(e=>e.classList.toggle('vu',e.id==='c-'+ciel));
 $('t').textContent=fr(m.temperature,1);$('phrase').textContent=r.phrase;$('conseil').textContent=r.conseil;
 mouiller(!!m.pluie);
 $('pluie').textContent=m.pluie?'Il pleut':'Au sec';jauge('bPluie',m.pluie_pct);
 $('pluieD').textContent='Plaque mouillée à '+fr(m.pluie_pct)+' % (brut '+m.pluie_brute+')';
 $('h').textContent=fr(m.humidite);jauge('bHum',m.humidite);
 $('hD').textContent=m.humidite==null?'BME280 non détecté':m.humidite<40?'Air sec':m.humidite<70?'Air confortable':'Air humide';
 $('lum').textContent=m.bh1750?fr(m.lumiere_pct):'--';jauge('bLum',m.bh1750?m.lumiere_pct:0);
 $('lux').textContent=m.bh1750?fr(m.lux)+' lux':'BH1750 non détecté';
 $('pres').textContent=fr(m.pression==null?null:Math.round(m.pression));
 if(!m.bme280)$('presD').textContent='BME280 non détecté';else if(!tendance)$('presD').textContent=m.pression<1005?'Basse, temps instable':m.pression>1022?'Haute, temps calme':'Dans la normale';
 $('vent').textContent=fr(m.vent_kmh,1);$('ventD').textContent=ventMot(m.vent_kmh);
 const hs=m.age_s!=null;$('etat').classList.toggle('hs',hs);
 // age_s : ajouté par le relais du Dell quand la station ne répond plus
 $('etatT').textContent=hs?'Injoignable depuis '+Math.ceil(m.age_s/60)+' min':'En direct';
 $('etat').title='Allumée depuis '+Math.floor(m.depuis_s/60)+' min';
}
let tendance=false;
function courbe(pts){
 const v=pts.filter(p=>p[1]!=null);
 $('courbe').hidden=v.length<2;if(v.length<2)return;
 const t0=v[0][0],t1=v[v.length-1][0],bas=Math.min(...v.map(p=>p[1])),haut=Math.max(...v.map(p=>p[1])),amp=Math.max(haut-bas,2),mil=(haut+bas)/2;
 const l=v.map(p=>`${((p[0]-t0)/(t1-t0)*600).toFixed(1)},${(48-(p[1]-mil)/amp*76).toFixed(1)}`).join(' L');
 $('trace').innerHTML=`<linearGradient id="g" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#ffc66b" stop-opacity=".42"/><stop offset="1" stop-color="#ffc66b" stop-opacity="0"/></linearGradient><path d="M${l} L600,96 L0,96Z" fill="url(#g)"/><path d="M${l}" fill="none" stroke="#ffc66b" stroke-width="2.5" stroke-linejoin="round" vector-effect="non-scaling-stroke"/>`;
 const duree=(t1-t0)/3600;
 $('depuis').textContent='il y a '+(duree<1?Math.round(duree*60)+' min':Math.round(duree)+' h');
 $('bornes').textContent='min '+fr(bas,1)+'°  max '+fr(haut,1)+'°';
 const ref=pts.find(p=>p[2]!=null&&t1-p[0]<=3*3600),der=pts[pts.length-1];
 tendance=!!ref&&der[2]!=null&&t1-ref[0]>=3600;
 if(tendance){const d=der[2]-ref[2];$('presD').textContent=d>1?'En hausse : le temps s\'améliore':d<-1?'En baisse : le temps se gâte':'Stable'}
}
// l'historique n'existe que derrière le relais du Dell
async function historique(){try{const r=await fetch('api/historique');if(r.ok)courbe(await r.json())}catch(e){}}
async function rafraichir(){
 try{const r=await fetch('api/mesures');if(!r.ok)throw 0;afficher(await r.json())}
 catch(e){$('etat').classList.add('hs');$('etatT').textContent='Injoignable, nouvel essai…'}
}
async function calibration(r){if(!r.ok)throw 0;const c=await r.json();$('cSec').textContent=c.sec;$('cMou').textContent=c.mouille;$('cMin').textContent=c.lux_min;$('cMax').textContent=c.lux_max}
document.querySelectorAll('[data-c]').forEach(b=>b.onclick=async()=>{
 try{await calibration(await fetch('api/calibration',{method:'POST',body:new URLSearchParams({capture:b.dataset.c})}));$('retour').textContent='Mesure enregistrée.'}
 catch(e){$('retour').textContent='Échec : la station ne répond pas.'}
});
if(!$('c-nuit').classList.contains('vu'))$('c-nuit').classList.add('vu');
fetch('api/calibration').then(calibration).catch(()=>{});rafraichir();historique();setInterval(rafraichir,3000);setInterval(historique,60000);
</script></body></html>)html";

static const char PAGE_MAJ[] PROGMEM = R"html(<!doctype html>
<html lang="fr"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Mise à jour · Station météo</title>
<style>body{font-family:system-ui,sans-serif;background:#0f172a;color:#e2e8f0;max-width:32rem;margin:3rem auto;padding:0 1rem}
button{font:inherit;padding:.6rem 1.2rem;border-radius:.5rem;border:0;background:#38bdf8;color:#0f172a;font-weight:600}
input{margin:1rem 0}</style></head><body>
<h1>Mettre à jour la station</h1>
<p>Dans Arduino IDE : Croquis &gt; Exporter les binaires compilés, puis choisis ici le fichier <code>station_meteo_connectee.ino.bin</code> (pas celui en <code>.merged.bin</code>).</p>
<form method="post" enctype="multipart/form-data"><input type="file" name="firmware" accept=".bin" required><br><button>Envoyer</button></form>
<p><a href="/" style="color:#38bdf8">Retour au tableau de bord</a></p>
</body></html>)html";
