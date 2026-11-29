const texts = {
  cs: {connect:'Připojení těžaře',shared:'Pool si ponechá 1 % z odměny za blok. Zbytek se dělí podle přijaté práce na stejném algoritmu v daném kole.',solo:'Při nálezu v režimu SOLO dostane nálezce 98 % odměny za svůj blok. Provize poolu činí 2 %.',maturity:'Po 60 potvrzeních posledního bloku kola se vypořádá provize. Čisté odměny těžaře se sčítají na jeho adrese. Výplata začíná na 20 CATH.',algo:'Algoritmus',url:'Připojení',user:'Tvoje adresa CATH, volitelně .worker',pass:'Heslo',example:'Příklad pro XMRig na RandomX',copy:'Kopírovat příkaz',copied:'Zkopírováno',copyfail:'Označ a zkopíruj příkaz výše.',activity:'Výkon poolu',combined:'Grafy zahrnují oba režimy. Mezery označují dobu bez měření.',period:'Období',wallet:'Peněženky',bible:'Číst Bibli',tip:'Poslední blok',identity:'Podpis výplatní adresy',ready:'Hlavní síť · pool vydává práci',paused:'Hlavní síť · pool čeká na úlohu',unavailable:'Aktuální údaje o poolu nejsou dostupné.',miners:'těžaři',blocks:'uzavřená kola',asof:'Čas měření',nodata:'Bez měření',periods:['15 minut','1 hodina','6 hodin','24 hodin','7 dní','30 dní','180 dní','365 dní']},
  en: {connect:'Connect a miner',shared:'The pool takes 1% of the block reward. Accepted work on the same algorithm in that round determines each miner’s share.',solo:'In SOLO mode the finder receives 98% of the reward for their block. The pool fee is 2%.',maturity:'The pool settles commission after the final block of a round reaches 60 confirmations. A miner’s net rewards accumulate by address, with payouts starting at 20 CATH.',algo:'Algorithm',url:'Connection',user:'Your CATH address, optionally .worker',pass:'Password',example:'XMRig example for RandomX',copy:'Copy command',copied:'Copied',copyfail:'Select and copy the command above.',activity:'Pool hashrate',combined:'Charts include both modes. Gaps indicate unobserved intervals.',period:'Period',wallet:'Wallets',bible:'Read the Bible',tip:'Latest block',identity:'Payout address signature',ready:'Mainnet · pool serving jobs',paused:'Mainnet · waiting for a job',unavailable:'Current pool data unavailable.',miners:'miners',blocks:'closed rounds',asof:'Observed',nodata:'No observations',periods:['15 minutes','1 hour','6 hours','24 hours','7 days','30 days','180 days','365 days']},
  de: {connect:'Miner verbinden',shared:'Der Pool behält 1 % der Blockbelohnung ein. Der Rest wird nach der angenommenen Arbeit für denselben Algorithmus in dieser Runde verteilt.',solo:'Im SOLO-Modus erhält der Finder 98 % der Belohnung für seinen Block. Die Poolgebühr beträgt 2 %.',maturity:'Nach 60 Bestätigungen des letzten Blocks einer Runde wird die Provision abgerechnet. Nettobeträge sammeln sich je Miner-Adresse. Ausgezahlt wird ab 20 CATH.',algo:'Algorithmus',url:'Verbindung',user:'Deine CATH-Adresse, optional mit .worker',pass:'Passwort',example:'XMRig-Beispiel für RandomX',copy:'Befehl kopieren',copied:'Kopiert',copyfail:'Den Befehl oben markieren und kopieren.',activity:'Hashrate des Pools',combined:'Die Diagramme umfassen beide Modi. Lücken kennzeichnen Zeiträume ohne Messung.',period:'Zeitraum',wallet:'Wallets',bible:'Bibel lesen',tip:'Letzter Block',identity:'Signatur der Auszahlungsadresse',ready:'Hauptnetz · Pool liefert Aufgaben',paused:'Hauptnetz · Pool wartet auf eine Aufgabe',unavailable:'Aktuelle Pooldaten sind nicht verfügbar.',miners:'Miner',blocks:'abgeschlossene Runden',asof:'Messzeit',nodata:'Keine Messwerte',periods:['15 Minuten','1 Stunde','6 Stunden','24 Stunden','7 Tage','30 Tage','180 Tage','365 Tage']}
};
const genesis = '699935a24cc576ea28fce38dfe5bd2ad3dc3ca6454d75be6d0dacb7d55326ddb';
const query = new URLSearchParams(location.search);
const lang = Object.hasOwn(texts,query.get('lang')) ? query.get('lang') : 'cs';
const t = texts[lang], el = id => document.getElementById(id);
const lanes = [['sha256d','SHA-256d',43433],['scrypt','Scrypt',43434],['randomx','RandomX',43435]];
const periods = [900,3600,21600,86400,604800,2592000,15552000,31536000];
const num = new Intl.NumberFormat(lang,{maximumFractionDigits:2});
let mode = query.get('mode')==='solo'?'solo':'pool', config, feed;
document.documentElement.lang=lang;
document.querySelectorAll('[data-t]').forEach(n=>{n.textContent=t[n.dataset.t]});
periods.forEach((v,i)=>el('period').add(new Option(t.periods[i],v)));
function child(parent,tag,content,cls) {
  const n=document.createElement(tag); if(content!==undefined)n.textContent=content; if(cls)n.className=cls; parent.append(n);return n;
}
function draw() {
  const parent=el('charts');parent.replaceChildren();
  for(const [key,name] of lanes){
    const card=child(parent,'article');child(card,'h3',name);
    const a=feed?.algorithms?.[key], data=feed?.windows?.[el('period').value]?.[key] ?? [];
    const display=v=>Number.isFinite(v)?num.format(v):'—';
    child(card,'div',display(a?.hashrate)+' H/s','metric');
    child(card,'small',t.miners+' '+display(a?.miners)+' · '+t.blocks+' '+display(a?.blocks));
    const canvas=child(card,'canvas');canvas.setAttribute('aria-label',name+' · H/s');
    const ctx=canvas.getContext('2d');const w=canvas.width=460,h=canvas.height=100;
    const valid=data.filter(x=>Array.isArray(x)&&Number.isFinite(x[1])&&Number.isFinite(x[2]));
    const max=Math.max(0,...valid.map(x=>x[2])); const range=Number(el('period').value);
    const end=feed?.observed_until || Date.now()/1000;
    ctx.strokeStyle='#e3d4bc';ctx.beginPath();ctx.moveTo(0,h-6);ctx.lineTo(w,h-6);ctx.stroke();
    if(valid.length){
      ctx.strokeStyle='#8a4134';ctx.lineWidth=3;ctx.beginPath();
      let last=null;
      for(const row of data){
        if(!Array.isArray(row)||!Number.isFinite(row[1])||!Number.isFinite(row[2])){last=null;continue}
        const x=4+(row[1]-(end-range))/range*(w-8),y=h-6-(max?row[2]/max*(h-15):0);
        if(last===null||row[0]!==last+1){ctx.moveTo(x,y);ctx.fillStyle='#8a4134';ctx.fillRect(x-2,y-2,4,4)}else ctx.lineTo(x,y);
        last=row[0];
      }
      ctx.stroke();
    }
    child(card,'div',valid.length?'0 – '+display(max)+' H/s':t.nodata,'limits');
  }
}
function setMode(next) {
  mode=next;
  const current=new URL(location.href);current.searchParams.set('lang',lang);current.searchParams.set('mode',mode);history.replaceState(null,'',current);
  document.querySelectorAll('[data-mode]').forEach(b=>b.setAttribute('aria-pressed',String(b.dataset.mode===mode)));
  document.querySelectorAll('nav a').forEach(a=>{a.href='?lang='+a.lang+'&mode='+mode;if(a.lang===lang)a.setAttribute('aria-current','page')});
  el('rule').textContent=mode==='solo'?t.solo:t.shared;
  const pw=mode==='solo'?'solo':'x';el('password').textContent=pw;
  const value=el('address').value.trim(); const valid=/^[1-9A-HJ-NP-Za-km-z]{95,106}(?:\.[a-zA-Z0-9_-]{1,40})?$/;
  const login=valid.test(value)?value:'YOUR_CATH_ADDRESS.worker';
  el('command').textContent=config?'xmrig -a rx/0 -o '+config.host+':43435 -u '+login+' -p '+pw:'…';
  el('example').textContent=t.example;
}
async function load() {
  try {
    const r=await fetch(config.feed,{cache:'no-store',signal:AbortSignal.timeout(8000)});if(!r.ok)throw Error();
    const f=await r.json(),age=Date.now()/1000-f.observed_until;
    if(f.network!=='cath-htp-mainnet'||f.genesis!==genesis||!Number.isFinite(age)||age>90||age< -30||!lanes.every(([k,,p])=>f.algorithms?.[k]?.port===p))throw Error();
    feed=f;el('state').textContent=f.ready?t.ready:t.paused;el('stamp').textContent=t.asof+' · '+new Date(f.observed_until*1000).toLocaleString(lang);
  } catch {feed=null;el('state').textContent=t.unavailable;el('stamp').textContent=''}
  draw();
}
document.querySelectorAll('[data-mode]').forEach(b=>b.onclick=()=>setMode(b.dataset.mode));
el('address').oninput=()=>setMode(mode);el('period').onchange=draw;
el('copy').onclick=async()=>{try{await navigator.clipboard.writeText(el('command').textContent);el('copied').textContent=t.copied}catch{el('copied').textContent=t.copyfail}};
setMode(mode);draw();
try {
  const r=await fetch('pool-config.json');if(!r.ok)throw Error();config=await r.json();
  if(!/^[a-zA-Z0-9.-]+$/.test(config.host))throw Error();
  for(const [key,name,port] of lanes){const tr=child(el('endpoints'),'tr');child(tr,'td',name);child(child(tr,'td'),'code',(key==='randomx'?'':'stratum+tcp://')+config.host+':'+port)}
  document.querySelectorAll('[data-link]').forEach(a=>{let href=config[a.dataset.link];if(a.dataset.link==='wallet')href+='?lang='+lang;if(a.dataset.link==='bible'&&lang!=='cs')href+=lang+'.html';a.href=href});
  setMode(mode);await load();setInterval(load,30000);
} catch {el('state').textContent=t.unavailable}
