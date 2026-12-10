#pragma once
// Page /log : affiche en direct le journal de la carte (voir log.h).
// Elle est dans le firmware (pas dans data/) : pas besoin de `uploadfs`, donc
// elle reste disponible même si le système de fichiers est vide.
#include <Arduino.h>

static const char LOG_PAGE[] PROGMEM = R"HTML(<!doctype html>
<html lang="fr"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Journal ESP32</title>
<style>
  :root{color-scheme:dark}
  *{box-sizing:border-box}
  body{margin:0;background:#0d1117;color:#c9d1d9;font:14px/1.4 system-ui,sans-serif;display:flex;flex-direction:column;height:100vh}
  header{display:flex;flex-wrap:wrap;gap:8px;align-items:center;padding:8px 12px;background:#161b22;border-bottom:1px solid #30363d}
  h1{font-size:15px;margin:0 8px 0 0}
  button,input{background:#21262d;color:#c9d1d9;border:1px solid #30363d;border-radius:6px;padding:5px 10px;font:inherit}
  button{cursor:pointer} button:hover{background:#30363d}
  input[type=search]{min-width:140px;flex:1;max-width:260px}
  #etat{margin-left:auto;font-size:12px;color:#8b949e}
  #etat.ok::before{content:"● ";color:#3fb950} #etat.ko::before{content:"● ";color:#f85149}
  #log{flex:1;overflow:auto;margin:0;padding:8px 12px;font:12.5px/1.45 ui-monospace,Consolas,monospace;white-space:pre-wrap;word-break:break-all}
  .l{display:block}
  .err{color:#ff7b72} .tls{color:#d2a8ff} .prim{color:#79c0ff} .wifi{color:#7ee787} .sep{color:#8b949e}
  label{font-size:13px;display:flex;align-items:center;gap:4px}
</style></head><body>
<header>
  <h1>Journal ESP32</h1>
  <button id="pause">Pause</button>
  <button id="clear">Effacer</button>
  <button id="dl">Télécharger</button>
  <label><input type="checkbox" id="auto" checked> Défilement auto</label>
  <input type="search" id="filtre" placeholder="Filtrer (ex: PRIM, E2…)">
  <span id="etat" class="ko">connexion…</span>
</header>
<pre id="log"></pre>
<script>
const $ = id => document.getElementById(id);
const zone = $('log');
let curseur = 0, pause = false, lignes = [], enCours = false;

function classe(l){
  if (/erreur|échec|impossible|illisible|\bE\d\d\b|errno/i.test(l)) return 'err';
  if (l.includes('[TLS]')) return 'tls';
  if (l.includes('[PRIM]')) return 'prim';
  if (l.includes('[wifi]')) return 'wifi';
  return '';
}
function rendre(){
  const f = $('filtre').value.toLowerCase();
  zone.textContent = '';
  const frag = document.createDocumentFragment();
  for (const l of lignes){
    if (f && !l.toLowerCase().includes(f)) continue;
    const s = document.createElement('span');
    s.className = 'l ' + classe(l);
    s.textContent = l;
    frag.appendChild(s);
  }
  zone.appendChild(frag);
  if ($('auto').checked) zone.scrollTop = zone.scrollHeight;
}
async function lire(){
  if (pause || enCours) return;
  enCours = true;
  try {
    const r = await fetch('/log/data?since=' + curseur, {cache:'no-store'});
    const texte = await r.text();
    const suivant = parseInt(r.headers.get('X-Next'));
    if (r.headers.get('X-Lost') === '1' && lignes.length)
      lignes.push('— lignes perdues (carte redémarrée ou lecture trop lente) —');
    if (!isNaN(suivant)) curseur = suivant;
    if (texte){
      lignes.push(...texte.split('\n').filter(x => x.length));
      if (lignes.length > 2000) lignes = lignes.slice(-2000);
      rendre();
    }
    $('etat').className = 'ok'; $('etat').textContent = 'en direct';
  } catch(e){
    $('etat').className = 'ko'; $('etat').textContent = 'carte injoignable';
  }
  enCours = false;
}
$('pause').onclick = () => { pause = !pause; $('pause').textContent = pause ? 'Reprendre' : 'Pause'; };
$('clear').onclick = () => { lignes = []; rendre(); };
$('filtre').oninput = rendre;
$('dl').onclick = () => {
  const a = document.createElement('a');
  a.href = URL.createObjectURL(new Blob([lignes.join('\n') + '\n'], {type:'text/plain'}));
  a.download = 'esp32-log.txt'; a.click();
};
lire(); setInterval(lire, 1000);
</script></body></html>
)HTML";
