(()=>{
const $=s=>document.querySelector(s),$$=s=>[...document.querySelectorAll(s)];
const esc=s=>String(s).replace(/[&<>"']/g,c=>'&#'+c.charCodeAt(0)+';');
const RK=['Bronze','Argent','Or','Platine','Diamant','Champion','Grand champion','Supersonic Legend'];
const COL=['#cd7f32','#bec3d2','#ffc828','#46dcdc','#4d95ff','#b26bff','#ff4a66','#ffffff'];
const RO=['','I','II','III','IV'];
const MN=['1v1','2v2','3v3','Hoops','Rumble','Dropshot','Snow Day','Heatseeker','Autre'];
let C=null,H=null,A=null,tab=-1,rev=-1,goalId=null,edit=-1,L=null,goalTimer,all=false;

const get=u=>fetch(u).then(r=>{if(!r.ok)throw 0;return r.json();});
const post=u=>fetch(u,{method:'POST'}).then(r=>{if(!r.ok)throw 0;});
function toast(t){const e=$('#toast');e.textContent=t;e.classList.add('on');clearTimeout(toast.t);toast.t=setTimeout(()=>e.classList.remove('on'),2600);}
const fail=()=>toast("L'écran n'a pas répondu. Vérifie qu'il est allumé, puis réessaie.");
const save=q=>fetch('/save?js=1&'+new URLSearchParams(q)).then(r=>{if(!r.ok)throw 0;});

const rankName=j=>RK[j.r]+(j.r<7?' '+RO[j.tier]:'');
const rankSub=j=>(j.r<7?'Division '+RO[j.div]:'')+(j.mmr>0?(j.r<7?', ':'')+j.mmr+' MMR':'');
// Icône de la carte SD, sinon un écusson dessiné
function badge(j){
  const n=j.r==7?3:j.tier,x=32-(n*9-3)/2;let b='';for(let i=0;i<n;i++)b+=`<path d="M${x+i*9} 20h6v22h-6z"/>`;
  return `<span class="badge"><svg viewBox="0 0 64 64" fill="${COL[j.r]}"><path d="M12 6h40l8 16-28 38L4 22z" fill="none" stroke="${COL[j.r]}" stroke-width="5"/>${b}</svg><img src="/icon?r=${j.r}&t=${j.tier}" alt="" hidden></span>`;
}
document.addEventListener('load',e=>{const t=e.target;if(t.matches&&t.matches('.badge img')){t.hidden=false;t.previousElementSibling.remove();}},true);

/* ---- navigation ---- */
const pages={'/':'match','/stats':'stats','/rangs':'rangs','/reglages':'reglages','/wifi':'wifi'};
function route(){
  const p=pages[location.pathname]||'match';
  $$('.page').forEach(s=>s.hidden=s.id!='p-'+p);
  $$('nav a').forEach(a=>(pages[a.getAttribute('href')]==p?a.setAttribute('aria-current','page'):a.removeAttribute('aria-current')));
  document.title=(p=='match'?'':$('#p-'+p+' h1').textContent+' - ')+'GoalDock';
  if(p=='rangs')loadRanks();if(p=='reglages')loadSet();if(p=='wifi')scan();
}
document.addEventListener('click',e=>{const a=e.target.closest('a[data-go]');if(!a||e.metaKey||e.ctrlKey)return;e.preventDefault();history.pushState(0,'',a.getAttribute('href'));route();scrollTo(0,0);});
addEventListener('popstate',route);

/* ---- match en direct ---- */
const tm=t=>Math.floor(Math.max(0,t)/60)+':'+String(Math.max(0,t)%60).padStart(2,'0');
function board(b,o,me,clock,sub,low){
  [['#sb',b],['#so',o]].forEach(([s,v])=>{const e=$(s);e.textContent=v;e.classList.toggle('l',String(v).length>1);});
  [['#nb',0,'Bleu'],['#no',1,'Orange']].forEach(([s,n,t])=>{const e=$(s);e.textContent=me==n?'Nous':t;e.className=me==n?'me':'';});
  $('#clock').textContent=clock;$('#clocksub').textContent=sub;$('.spot').classList.toggle('low',!!low);
}
function drawBoard(){
  if(L&&L.on){board(L.b,L.o,L.me,(L.ot?'+':'')+tm(L.t),L.ot?'Prolongation':'En direct',!L.ot&&L.t<=30);return;}
  const m=H&&H.m[0];
  if(!m){board(0,0,-1,'Prêt','Lance un match');return;}
  const us=m.org?m.t:m.u,th=m.org?m.u:m.t;
  board(us,th,m.org?1:0,m.w?'Gagné':'Perdu',m.d);
}
function showGoal(g){
  const e=$('#goal');e.className='goal on t'+g.team;
  e.innerHTML='<b>But !</b><span></span>';
  e.lastChild.textContent=[g.name||(g.mine?'Pour nous':'Adversaire'),g.speed?g.speed+' km/h':'',g.assist?'passe de '+g.assist:''].filter(Boolean).join(', ');
  clearTimeout(goalTimer);goalTimer=setTimeout(()=>e.className='goal',4000);
}
async function poll(){
  let wait=document.hidden?5000:location.pathname=='/'?1000:4000;
  if(!document.hidden)try{
    L=await get('/live');
    const k=$('#link');k.className='link';k.textContent=L.on?'Match en cours':'Écran connecté';
    if(goalId!==null&&L.goal.id!=goalId&&L.on)showGoal(L.goal);
    goalId=L.goal.id;
    if(L.rev!=rev){H=await get('/hist');rev=L.rev;drawForm();drawStats();}
    if(L.cfg!=poll.cfg){poll.cfg=L.cfg;A=await get('/all');drawRanks();}
    drawBoard();
  }catch(e){const k=$('#link');k.className='link off';k.textContent='Écran injoignable';wait=3000;}
  setTimeout(poll,wait);
}
function drawRanks(){
  const l=A.filter(j=>j.show);
  $('#ranks').innerHTML=l.map(j=>`<div class="row rank">${badge(j)}<div><span class="num" style="color:${COL[j.r]}">${rankName(j)}</span><span class="sub">${MN[j.m]}, ${rankSub(j)}</span></div>
  <div class="steps"><div class="step"><span>Division</span><button data-s="div" data-v="-1" data-m="${j.m}" aria-label="Division moins, ${MN[j.m]}">−</button><button data-s="div" data-v="1" data-m="${j.m}" aria-label="Division plus, ${MN[j.m]}">+</button></div>
  <div class="step"><span>MMR</span><button data-s="mmr" data-v="-10" data-m="${j.m}" aria-label="MMR moins 10, ${MN[j.m]}">−10</button><button data-s="mmr" data-v="10" data-m="${j.m}" aria-label="MMR plus 10, ${MN[j.m]}">+10</button></div></div></div>`).join('')
  ||'<p class="empty">Aucun mode affiché. Choisis-les dans la page <a href="/rangs" data-go>Rangs</a>.</p>';
}
$('#ranks').onclick=e=>{const b=e.target.closest('button');if(!b)return;const d=b.dataset;
  get(`/step?m=${d.m}&what=${d.s}&v=${d.v}`).then(j=>{const i=A.findIndex(x=>x.m==j.m);A[i]={...j,show:true};const s=`button[data-s=${d.s}][data-v="${d.v}"][data-m="${d.m}"]`;drawRanks();$(s).focus();}).catch(fail);};
function drawForm(){
  $('#form').innerHTML=H.m.slice(0,5).map(m=>`<div class="row res"><span class="num ${m.w?'win':'loss'}">${m.u} - ${m.t}</span><span>${m.w?'Victoire':'Défaite'}${m.ot?' en prolongation':''}<span class="sub" style="display:block">${MN[m.m]}${m.rk?' compétitif':''}, ${m.d}</span></span><span class="sub">${m.g} but${m.g>1?'s':''}</span></div>`).join('')
  ||'<p class="empty">Tes prochains matchs s\'afficheront ici dès la fin de la partie.</p>';
}

/* ---- statistiques ---- */
const inTab=m=>tab<0||(tab==3?m>2:m==tab);
$('#tabs').onclick=e=>{const b=e.target.closest('button');if(b){tab=+b.dataset.t;drawStats();$(`#tabs [data-t="${tab}"]`).focus();}};
const fr=(v,d=1)=>v.toFixed(d).replace('.',',');
function drawStats(){
  $('#tabs').innerHTML=[[-1,'Tous'],[0,'1v1'],[1,'2v2'],[2,'3v3'],[3,'Autres']].map(([t,n])=>`<button data-t="${t}" aria-pressed="${t==tab}">${n}</button>`).join('');
  const t=Array(8).fill(0);H.tot.forEach((a,i)=>{if(inTab(i))a.forEach((v,k)=>t[k]+=v);});
  const [n,w,gf,ga,g,a,sv,sh]=t,l=H.m.filter(x=>inTab(x.m)),box=$('#stats');
  if(!n){box.innerHTML='<p class="empty">Aucun match dans ce mode pour le moment. Joue une partie jusqu\'au bout et elle apparaîtra ici.</p>';return;}
  let cur=0,best=0,run=0;
  for(const m of l){if(!cur)cur=m.w?1:-1;else if((cur>0)==!!m.w)cur+=m.w?1:-1;else break;}
  for(const m of l){run=m.w?run+1:0;best=Math.max(best,run);}
  const fact=(v,s)=>`<div><b>${v}</b><span>${s}</span></div>`;
  box.innerHTML=`<div class="sum"><div class="pct">${Math.round(100*w/n)}<small> %</small></div><div><p>de victoires sur ${n} match${n>1?'s':''}</p>
  <div class="vd">${w?`<i style="flex:${w}">${w} V</i>`:''}${n-w?`<i style="flex:${n-w};background:var(--ko);text-align:right">${n-w} D</i>`:''}</div></div></div>
  <div class="facts">${fact(fr(g/n),'buts par match')}${fact(fr(a/n),'passes par match')}${fact(fr(sv/n),'arrêts par match')}${fact(sh?Math.round(100*g/sh)+' %':'0 %','de tirs marqués')}${fact(fr(gf/n)+' - '+fr(ga/n),'score moyen')}${fact((cur>0?cur+' V':-cur+' D'),'série en cours')}${fact(best,'victoires de suite au mieux')}</div>${tab<0&&H.rec&&H.rec.hit?`<p class="rec">Frappe la plus rapide : <b>${H.rec.hit} km/h</b>, le ${H.rec.hitd.slice(0,5)}.${H.rec.goal?` But le plus rapide : <b>${H.rec.goal} km/h</b>, le ${H.rec.goald.slice(0,5)}.`:''}</p>`:''}
  <h2>Écart de buts, match par match</h2><div class="chart">${chart(l.slice(0,30).reverse())}</div><p class="tip" id="tip">Au-dessus de la ligne, tu gagnes. Touche une barre pour le détail.</p>
  <h2 style="margin-top:2rem">Tous les matchs</h2><div class="tw"><table><thead><tr><th>Date</th><th>Mode</th><th>Score</th><th>Buts</th><th>Passes</th><th>Arrêts</th><th><span class="sr">Supprimer</span></th></tr></thead><tbody>${
  l.slice(0,all?100:15).map(m=>`<tr><td>${m.d}</td><td>${MN[m.m]}${m.rk?' compétitif':''}</td><td><b class="${m.w?'win':'loss'}">${m.u} - ${m.t}</b>${m.ot?' prol.':''}</td><td>${m.g}</td><td>${m.a}</td><td>${m.sv}</td><td><button data-del="${m.ts}" aria-label="Supprimer le match du ${m.d}">Supprimer</button></td></tr>`).join('')}</tbody></table></div>
  <div class="acts">${!all&&l.length>15?`<button id="more">Afficher les ${l.length} matchs</button>`:''}<a class="btn" href="/hist.csv">Exporter pour Excel</a><button class="danger" id="clr">Effacer tous les matchs</button></div>`;
}
function chart(l){
  const W=900,h=250,mid=h/2,mx=Math.max(3,...l.map(m=>Math.abs(m.u-m.t))),s=W/Math.max(l.length,12),bw=Math.min(s-4,46);
  return `<svg viewBox="0 0 ${W} ${h}" role="img" aria-label="Écart de buts des ${l.length} derniers matchs">`+l.map((m,i)=>{
    const d=m.u-m.t,v=Math.max(Math.abs(d),.25)/mx*(mid-22),x=i*s+(s-bw)/2,up=m.w;
    return `<g data-i="${m.d} : ${m.w?'victoire':'défaite'} ${m.u} - ${m.t} en ${MN[m.m]}" tabindex="0"><rect x="${i*s}" y="0" width="${s}" height="${h}" fill="transparent"/><rect x="${x}" y="${up?mid-v:mid}" width="${bw}" height="${v}" fill="var(--${up?'ok':'ko'})"/>${s>28?`<text x="${x+bw/2}" y="${up?mid-v-6:mid+v+16}" text-anchor="middle">${d>0?'+':''}${d}</text>`:''}</g>`;}).join('')
    +`<path d="M0 ${mid}H${W}" stroke="#f3f6ff" stroke-width="3"/></svg>`;
}
['click','focusin','mouseover'].forEach(v=>$('#stats').addEventListener(v,e=>{const g=e.target.closest('[data-i]');if(g)$('#tip').textContent=g.dataset.i;}));
$('#stats').addEventListener('click',e=>{const d=e.target.dataset.del;
  if(d&&confirm('Supprimer ce match ? Les statistiques seront recalculées.'))post('/histdel?ts='+d).then(reload).catch(fail);
  if(e.target.id=='more'){all=true;drawStats();}
  if(e.target.id=='clr'&&confirm('Effacer tous les matchs et toutes les statistiques ? Cette action est définitive.'))post('/histclear').then(reload).catch(fail);});
const reload=()=>get('/hist').then(j=>{H=j;drawForm();drawStats();drawBoard();toast('Statistiques mises à jour');});

/* ---- rangs ---- */
const loadRanks=()=>Promise.all([get('/all'),get('/config')]).then(([a,c])=>{A=a;C=c;drawModes();drawRanks();$('#rls').href='https://rlstats.net/profile/Epic/'+encodeURIComponent(c.pseudo);}).catch(fail);
const opts=(a,v)=>a.map(([k,t])=>`<option value="${k}"${k==v?' selected':''}>${t}</option>`).join('');
function drawModes(){
  $('#modes').innerHTML=A.map(j=>`<div class="row mode">${badge(j)}<div><span class="num" style="font-weight:800;font-size:1.5rem;line-height:1.1">${MN[j.m]}</span><span class="sub" style="display:block"><span style="color:${COL[j.r]}">${rankName(j)}</span>, ${rankSub(j)||'non renseigné'}</span></div>
  <label class="chk"><input type="checkbox" data-show="${j.m}"${j.show?' checked':''}>Sur l'écran</label><button data-edit="${j.m}" aria-expanded="${edit==j.m}">${edit==j.m?'Fermer':'Modifier'}</button>
  ${edit==j.m?`<form class="edit" data-m="${j.m}"><label class="f">Rang<select name="rank">${opts(RK.map((t,i)=>[i,t]),j.r)}</select></label><label class="f">Niveau<select name="tier">${opts([1,2,3].map(i=>[i,RO[i]]),j.tier)}</select></label><label class="f">Division<select name="div">${opts([1,2,3,4].map(i=>[i,RO[i]]),j.div)}</select></label><label class="f">MMR<input type="number" name="mmr" min="0" max="5000" value="${j.mmr}"></label><button class="main">Enregistrer</button></form>`:''}</div>`).join('');
}
$('#modes').onclick=e=>{const b=e.target.closest('[data-edit]');if(!b)return;edit=edit==b.dataset.edit?-1:+b.dataset.edit;drawModes();$(`[data-edit="${b.dataset.edit}"]`).focus();};
$('#modes').onchange=e=>{const m=e.target.dataset.show;if(m!==undefined)save({['s'+m]:e.target.checked?1:0}).then(()=>{A[m].show=e.target.checked;drawRanks();toast(MN[m]+(e.target.checked?' affiché':' retiré')+" sur l'écran");}).catch(fail);};
$('#modes').onsubmit=e=>{e.preventDefault();const f=new FormData(e.target);save({mode:e.target.dataset.m,rank:f.get('rank'),tier:f.get('tier'),div:f.get('div'),mmr:parseInt(f.get('mmr'))||0}).then(()=>{edit=-1;toast('Rang enregistré');return loadRanks();}).catch(fail);};

/* import : page rlstats.net enregistrée, ou {"rank":"Diamond II","div":1,"mmr":1180,"mode":1} */
const EN=['bronze','silver','gold','platinum','diamond','champion','grand champion','supersonic legend'],RI={i:1,ii:2,iii:3,iv:4};
const num=t=>{const m=String(t||'').toLowerCase().match(/(iv|iii|ii|i|[1-4])\s*$/);return m?RI[m[1]]||+m[1]:1;};
function rankOf(t){t=(t||'').toLowerCase();for(let i=7;i>=0;i--)if(t.includes(EN[i]))return{rank:i,tier:Math.min(num(t),3)};return null;}
const RS=['1v1 Duel','2v2 Doubles','3v3 Standard','2v2 Hoops','3v3 Rumble','3v3 Dropshot','3v3 Snow Day','2v2 Heatseeker'];
async function imp(txt){
  const out=[];
  if(/<table|<html/i.test(txt)){
    const doc=new DOMParser().parseFromString(txt,'text/html');
    RS.forEach((name,i)=>{
      const th=[...doc.querySelectorAll('th')].find(x=>x.textContent.trim()==name);if(!th)return;   // 1re occurrence = saison en cours
      const hr=th.parentElement,c=[...hr.children].indexOf(th),rows=[...hr.parentElement.children],h=rows.indexOf(hr);
      const cell=k=>rows[h+k]&&rows[h+k].children[c],r=rankOf(cell(1)&&cell(1).textContent.trim());if(!r)return;
      const c3=cell(3)&&cell(3).cloneNode(true);if(c3)c3.querySelectorAll('mmr').forEach(x=>x.remove());
      out.push({mode:i,...r,div:num(cell(2)&&cell(2).textContent.trim()),mmr:c3?parseInt(c3.textContent.replace(/\D/g,''))||0:0});
    });
  }else try{const j=JSON.parse(txt),r=rankOf(j.rank);if(r)out.push({mode:j.mode??1,...r,div:num(j.div),mmr:parseInt(j.mmr)||0});}catch(e){}
  const msg=$('#dropmsg');
  if(!out.length){msg.textContent='Aucun rang trouvé dans ce fichier. Enregistre la page de ton profil rlstats.net, puis réessaie.';return;}
  try{for(const o of out)await save(o);msg.textContent=out.length+' mode'+(out.length>1?'s':'')+' mis à jour : '+out.map(o=>MN[o.mode]).join(', ')+'.';loadRanks();}catch(e){fail();}
}
const read=f=>f&&f.text().then(imp),dz=$('#drop');
dz.ondragover=e=>{e.preventDefault();dz.classList.add('over');};dz.ondragleave=()=>dz.classList.remove('over');
dz.ondrop=e=>{e.preventDefault();dz.classList.remove('over');read(e.dataTransfer.files[0]);};
$('#file').onchange=e=>{read(e.target.files[0]);e.target.value='';};

/* ---- réglages ---- */
function loadSet(){get('/config').then(c=>{C=c;
  $('#set').innerHTML=`<fieldset><legend>Pseudo</legend><div class="inline"><label class="f">Nom affiché sur l'écran<input name="pseudo" maxlength="16" value="${esc(c.pseudo)}" autocomplete="off"></label><button class="main">Enregistrer</button></div></fieldset>
  <fieldset><legend>Pages de l'écran</legend><div class="grid2">${['Statistiques 1v1','Statistiques 2v2','Statistiques 3v3','5 derniers matchs'].map((t,i)=>`<label class="chk"><input type="checkbox" data-k="p${i}"${c.page[i]?' checked':''}>${t}</label>`).join('')}</div>
  <p class="sub">Les rangs à afficher se choisissent dans la page Rangs.</p>
  <label class="f" style="margin-top:1rem">Changer de page toutes les <output>${c.rot}</output> secondes<input type="range" data-k="rot" min="2" max="60" value="${Math.min(c.rot,60)}"></label></fieldset>
  <fieldset><legend>Luminosité</legend><label class="f">Écran, <output>${c.bright}</output> %<input type="range" data-k="bright" min="5" max="100" value="${c.bright}"></label>${c.led===false?'':`<label class="f">LED, <output>${c.ledb}</output> %<input type="range" data-k="ledb" min="0" max="100" value="${c.ledb}"></label>`}</fieldset>${c.maj?`
  <fieldset><legend>Mise à jour</legend><p class="sub">Choisis le fichier <b>goaldock-rond.bin</b>, puis touche l'écran pour accepter.</p>
  <div class="acts"><label class="btn file maj">Choisir le fichier<input type="file" id="maj" accept=".bin"></label></div><p id="majm" role="status"></p></fieldset>`:''}
  <fieldset><legend>À propos</legend><dl><dt>Version</dt><dd>${esc(c.ver)}</dd><dt>Adresse</dt><dd>${esc(c.ip)}</dd><dt>Wi-Fi</dt><dd>${esc(c.wifi)}, signal ${c.rssi} dBm. <a href="/wifi" data-go>Changer de réseau</a></dd><dt>Carte SD</dt><dd>${c.sd?'détectée':'absente, les écussons dessinés sont utilisés'}</dd><dt>Allumé depuis</dt><dd>${Math.floor(c.up/3600)} h ${Math.floor(c.up/60)%60} min</dd></dl></fieldset>`;}).catch(fail);}
$('#set').onsubmit=e=>{e.preventDefault();const v=e.target.pseudo.value.trim();if(!v)return toast('Écris un pseudo avant d\'enregistrer');save({pseudo:v}).then(()=>toast('Pseudo enregistré')).catch(fail);};
let prev=0;
$('#set').oninput=e=>{const k=e.target.dataset.k;if(e.target.type!='range')return;e.target.parentElement.querySelector('output').textContent=e.target.value;
  if(k!='rot'&&Date.now()-prev>200){prev=Date.now();save({tmp:1,[k]:e.target.value}).catch(()=>{});}};   // aperçu immédiat, sans écrire en mémoire
$('#set').onchange=e=>{const t=e.target,k=t.dataset.k;if(t.id=='maj'){const f=t.files[0];t.value='';if(f)maj(f);return;}if(k)save({[k]:t.type=='checkbox'?(t.checked?1:0):t.value}).then(()=>toast('Réglage enregistré')).catch(fail);};

/* ---- mise à jour par Wi-Fi (écran rond) ---- */
const pause=ms=>new Promise(r=>setTimeout(r,ms));
let majOn=false;
async function maj(f){
  if(majOn)return;majOn=true;
  const dit=t=>{const p=$('#majm');if(p)p.textContent=t;};dit('');
  try{
    const b=await f.arrayBuffer(),v=new DataView(b),m=new TextDecoder('latin1').decode(b).match(/GoalDockRond-version:([\d.]+);/);
    if(b.byteLength<1e5||v.getUint8(0)!=0xE9||v.getUint8(12)!=9||v.getUint32(32,true)!=0xABCD5432||!m)throw Error("Ce fichier n'est pas une mise à jour de l'écran rond. Choisis goaldock-rond.bin.");
    const ask=(u,k,o)=>fetch(u,{...o,headers:{'X-GoalDock':k}}).then(async r=>{const t=await r.text();if(!r.ok)throw Error(t);return t;});
    const k=await ask('/maj/demande?v='+m[1],'1',{method:'POST'});
    dit("Version "+m[1]+" : touche l'écran GoalDock pour accepter.");
    for(let e;(e=await ask('/maj/etat',k))!='ok';await pause(700))if(e!='attend')throw Error("La mise à jour n'a pas été acceptée sur l'écran.");
    await new Promise((ok,ko)=>{const x=new XMLHttpRequest();x.open('POST','/maj');x.setRequestHeader('X-GoalDock',k);x.setRequestHeader('Content-Type','application/octet-stream');
      x.upload.onprogress=e=>dit(e.loaded<e.total?'Envoi : '+Math.round(100*e.loaded/e.total)+' %':"Installation… L'écran s'éteint quelques secondes, ne le débranche pas.");
      x.onload=()=>x.status==200?ok():ko(Error(x.responseText));x.onerror=()=>ko(Error("L'envoi a été coupé. L'écran garde sa version actuelle. Réessaie."));x.send(b);});
    dit("L'écran redémarre…");
    let c=null;const t0=Date.now();
    while(!c&&Date.now()-t0<9e4){await pause(3000);c=await Promise.race([get('/config'),pause(4000)]).catch(()=>null);}
    if(!c)throw Error("L'écran n'est pas revenu sur ce réseau. Regarde ce qu'il affiche.");
    if(c.ver!=m[1])throw Error("La nouvelle version n'a pas démarré : l'écran est revenu à la version "+c.ver+'.');
    dit('Version '+c.ver+' installée.');toast('Mise à jour terminée');setTimeout(()=>location.reload(),2500);
  }catch(e){dit(e instanceof TypeError?"L'écran n'a pas répondu. Vérifie qu'il est allumé, puis réessaie.":e.message);}
  majOn=false;
}

/* ---- Wi-Fi ---- */
let scanning=false;
function scan(){
  if(scanning)return;scanning=true;const n=$('#nets');n.innerHTML='<p class="empty">Recherche des réseaux…</p>';
  get('/scan').then(l=>{const seen={};l=l.filter(x=>x.s&&!seen[x.s]&&(seen[x.s]=1)).sort((a,b)=>b.r-a.r);
    n.innerHTML=l.map(x=>`<button type="button" data-ssid="${esc(x.s)}" aria-pressed="false"><span>${esc(x.s)}</span><small>${x.r>-60?'très bon signal':x.r>-75?'bon signal':'signal faible'}${x.l?'':', ouvert'}</small></button>`).join('')||'<p class="empty">Aucun réseau trouvé. Rapproche l\'écran de ta box, puis cherche à nouveau.</p>';
  }).catch(()=>n.innerHTML='<p class="empty">La recherche a échoué. Réessaie, ou écris le nom du réseau.</p>').finally(()=>scanning=false);
}
$('#rescan').onclick=scan;
$('#nets').onclick=e=>{const b=e.target.closest('[data-ssid]');if(!b)return;$$('#nets button').forEach(x=>x.setAttribute('aria-pressed',x==b));$('#wf').ssid.value=b.dataset.ssid;$('#wf').pass.focus();};
$('#wf').onsubmit=e=>{e.preventDefault();fetch('/wifi',{method:'POST',body:new URLSearchParams(new FormData(e.target))}).then(r=>{if(!r.ok)throw 0;$('#wf').hidden=true;$('#wdone').hidden=false;}).catch(fail);};

route();poll();
})();
