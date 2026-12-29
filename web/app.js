"use strict";
/* Smart Hostel front end. The hero, rail, cards, flight animation and cursor are
   the original design. The data and every decision come from the C server.
   Names typed by students always go through esc() before they reach the page. */
const IMG=k=>`/img/${k}.jpg`;
const $=s=>document.querySelector(s), $$=s=>[...document.querySelectorAll(s)];
const esc=t=>String(t).replace(/[&<>"']/g,c=>`&#${c.charCodeAt(0)};`);
const ICON={pin:'<svg viewBox="0 0 24 24"><path d="M12 21s7-6.2 7-11.5A7 7 0 0 0 5 9.5C5 14.8 12 21 12 21z"/><circle cx="12" cy="9.5" r="2.5"/></svg>',
star:'<svg viewBox="0 0 24 24"><path d="M12 2.8l2.8 5.9 6.4.8-4.7 4.4 1.2 6.4L12 17.1l-5.7 3.2 1.2-6.4L2.8 9.5l6.4-.8z"/></svg>',
heart:'<svg viewBox="0 0 24 24"><path d="M12 20s-7.5-4.6-7.5-10A4.3 4.3 0 0 1 12 7.3 4.3 4.3 0 0 1 19.5 10c0 5.4-7.5 10-7.5 10z"/></svg>'};

/* ---------- slides ---------- */
const SL=[
 {img:'campus',title:['SMART HOSTEL ROOMS'],thumb:2,h:'Three wings',p:'Thirty rooms with two beds each, across A, B and C wings',pos:'center 62%'},
 {img:'block',title:['FIND YOUR ROOMMATE'],thumb:1,h:'Pick your roommate',p:'Invite someone you know. You share a room only if they accept',pos:'center 55%'},
 {img:'twin',title:['CHOOSE','YOUR ROOM'],thumb:0,h:'Rank three rooms',p:'Pairs with the higher CGPA are placed first, in the order they ranked',pos:'center 40%'}];
const TH=['room-3','block','campus'];
const slidesEl=$('#slides');
SL.forEach((s,i)=>{
  const d=document.createElement('div');d.className='slide';d.dataset.i=i;
  const words=s.title.map(line=>line.split(' ').map(w=>`<span class="w"><span>${w}</span></span>`).join(' ')).join('<br>');
  d.innerHTML=`<div class="ph" style="background-image:url('${IMG(s.img)}');background-position:${s.pos}"></div><div class="tint"></div><div class="ttl">${words}</div>`;
  d.style.zIndex=i===0?2:0;d.style.visibility=i===0?'visible':'hidden';
  slidesEl.appendChild(d);
});
$$('#clouds div').forEach(d=>d.style.backgroundImage=`url('${IMG('clouds')}')`);
$('#topcloud').style.backgroundImage=`url('${IMG('clouds')}')`;
const rail=$('#rail');
const thumbs=TH.map((k,i)=>{const t=document.createElement('button');t.className='thumb';t.style.backgroundImage=`url('${IMG(k)}')`;t.dataset.i=i;t.setAttribute('aria-label',SL.find(s=>s.thumb===i).h);rail.appendChild(t);return t;});
let cur=0,busy=false,timer=null;
const slideEls=$$('.slide');

function layoutRail(active,instant){
  const W=innerWidth,H=Math.max(innerHeight,680);
  const B=Math.max(96,Math.min(W*.113,190)), S=Math.max(46,Math.min(W*.054,92)), gap=Math.max(8,W*.009);
  const cx=W*.855, top=74+H*.085;
  let y=top;const ti=SL[active].thumb;
  thumbs.forEach((t,i)=>{
    const d=i===ti?B:S;
    if(instant)t.style.transition='none';
    t.style.width=t.style.height=d+'px';t.style.left=(cx-d/2)+'px';t.style.top=y+'px';
    t.classList.toggle('on',i===ti);
    if(i===ti)t._c=y+d/2;
    y+=d+gap;
    if(instant){t.offsetWidth;t.style.transition='';}
  });
  const cy=thumbs[ti]._c;
  [['#r1',B*.5+W*.05],['#r2',B*.5+W*.108]].forEach(([s,r])=>{const e=$(s);e.style.width=e.style.height=2*r+'px';e.style.left=(cx-r)+'px';e.style.top=(cy-r)+'px';});
  const cn=$('#conn'),L=Math.max(40,W*.047);cn.style.width=L+'px';cn.style.left=(cx-B/2-L-W*.008)+'px';cn.style.top=(cy-1.5)+'px';
  const cap=$('#cap'),bh=Math.max(84,W*.065);cap.querySelector('.bar').style.height=bh+'px';
  cap.style.left='auto';cap.style.right=(W-(cx-B/2-L-W*.008)+Math.max(16,W*.014))+'px';cap.style.top=(cy-bh*.42)+'px';
}
function setCap(i,show){
  const cap=$('#cap');cap.classList.remove('show');cap.querySelector('.bar').style.transform='scaleY(0)';$('#conn').style.transform='scaleX(0)';
  setTimeout(()=>{cap.querySelector('h3').textContent=SL[i].h;cap.querySelector('p').textContent=SL[i].p;
    $('#conn').style.transform='scaleX(1)';cap.querySelector('.bar').style.transform='scaleY(1)';setTimeout(()=>cap.classList.add('show'),180);},show||650);
}
const ease=t=>t<.5?4*t*t*t:1-Math.pow(-2*t+2,3)/2;
function mask(el,p){const a=(p*135-35).toFixed(2),b=(p*135).toFixed(2);const m=`linear-gradient(to left,#000 ${a}%,rgba(0,0,0,.6) ${((+a+ +b)/2).toFixed(2)}%,transparent ${b}%)`;el.style.webkitMaskImage=m;el.style.maskImage=m;}
function go(n){
  if(busy||n===cur)return;busy=true;clearTimeout(timer);
  const A=slideEls[cur],B=slideEls[n];
  B.style.visibility='visible';B.style.zIndex=3;A.style.zIndex=2;mask(B,0);
  slideEls.forEach((s,i)=>{if(i!==cur&&i!==n){s.style.visibility='hidden';s.style.zIndex=0;}});
  const pa=A.querySelector('.ph'),pb=B.querySelector('.ph'),mist=$('#mist');
  // reset incoming title words
  B.querySelectorAll('.w>span').forEach(s=>{s.style.transition='none';s.style.transform='none';});
  layoutRail(n);setCap(n);
  const t0=performance.now(),D=1250;
  (function f(){const t=Math.min(1,(performance.now()-t0)/D),e=ease(t);
    mask(B,e);pb.style.transform=`scale(${1.12-.08*e}) translateX(${(1-e)*2}%)`;pa.style.transform=`scale(${1.04+.05*e}) translateX(${-e*2}%)`;
    const edge=100-(e*135-17.5);mist.style.left=edge+'%';mist.style.opacity=(Math.sin(Math.PI*t)*.95).toFixed(3);
    if(t<1)requestAnimationFrame(f);else{B.style.webkitMaskImage=B.style.maskImage='none';A.style.visibility='hidden';A.style.zIndex=0;B.style.zIndex=2;mist.style.opacity=0;cur=n;busy=false;kb();sched();}
  })();
}
let kbA=null;
function kb(){ // slow ken burns on the live slide
  const ph=slideEls[cur].querySelector('.ph'),t0=performance.now(),me=cur;
  (function f(){if(cur!==me||busy)return;const t=(performance.now()-t0)/1000;ph.style.transform=`scale(${1.04+Math.min(t,12)*.0035}) translate(${px*-.6}%,${py*-.5}%)`;requestAnimationFrame(f);})();
}
function sched(){if(matchMedia('(prefers-reduced-motion:reduce)').matches)return;clearTimeout(timer);timer=setTimeout(()=>go((cur+1)%SL.length),5200);}
thumbs.forEach(t=>t.addEventListener('click',()=>{const n=SL.findIndex(s=>s.thumb===+t.dataset.i);go(n);}));

/* pointer parallax */
let px=0,py=0;
addEventListener('pointermove',e=>{px=(e.clientX/innerWidth-.5)*2;py=(e.clientY/innerHeight-.5)*2;});

/* ---------- intro ---------- */
layoutRail(0,true);
setTimeout(()=>{
  const hero=$('#hero');
  slideEls[0].querySelectorAll('.w>span').forEach((s,i)=>{s.style.transition=`transform 1.15s var(--out) ${i*.09}s`;});
  thumbs.forEach((t,i)=>{t.style.transition+=`, transform .9s var(--out) ${.35+i*.14}s`;});
  hero.classList.remove('intro');
  setTimeout(()=>thumbs.forEach(t=>t.style.transition=''),1600);
  setCap(0,900);kb();sched();
},250);

/* ---------- scroll ---------- */
const nav=$('#nav');
function onScroll(){
  const y=scrollY,H=innerHeight;
  slidesEl.style.transform=`translateY(${y*.42}px)`;
  $('#clouds').style.transform=`translateY(${-y*.38}px) scale(${1+y/H*.35})`;
  const tc=$('#topcloud');tc.style.opacity=Math.min(1,y/(H*.45)).toFixed(3);tc.style.transform=`scaleY(-1) translateY(${-y*.25}px)`;
  rail.style.transform=`translateY(${y*.2}px)`;rail.style.opacity=Math.max(0,1-y/(H*.5));
  nav.classList.toggle('solid',y>H*.3);
}
addEventListener('scroll',onScroll,{passive:true});
addEventListener('resize',()=>{layoutRail(cur,true);onScroll();});

/* ---------- talking to the C server ---------- */
let S=null,raw='',toastT;
let wing='',show='all',all=false,picks=[],view=null,tab='allocation',door='login',sure='',marked=new Set();
function toast(t,bad){const e=$('#toast');e.textContent=t;e.className='on'+(bad?' bad':'');clearTimeout(toastT);toastT=setTimeout(()=>e.className='',4200);}
async function api(path,body){
  let r;
  try{r=await fetch('/api/'+path,body&&{method:'POST',headers:{'X-Smart-Hostel':'1'},body:new URLSearchParams(body)});}
  catch{throw new Error('Smart Hostel is not running. Start it again, then reload this page.');}
  const d=await r.json();if(!r.ok)throw new Error(d.error);return d;
}
async function act(path,body,done){
  sure='';
  try{await api(path,body||{});await load(true);if(done)toast(done);return true;}
  catch(e){toast(e.message,true);await load(true).catch(()=>{});return false;}
}
async function load(force){
  const s=await api('state');
  if(s.role==='office'&&view&&view.k==='office'&&tab==='structures')s.ds=await api('structures');
  const t=JSON.stringify(s);if(!force&&t===raw)return;
  const before=S&&S.me&&S.me.usn;S=s;raw=t;
  if(S.me&&(before!==S.me.usn||!picks.length)&&S.group)picks=[...S.group.choices];
  if(before&&!S.me)picks=[];
  picks=picks.filter(n=>S.rooms.some(r=>r.name===n));
  drawHome();drawView();
}
const day=t=>new Date(t*1000).toLocaleDateString('en-IN',{day:'numeric',month:'short'});
const avg=sum=>(sum/200).toFixed(2), cg=c=>(c/100).toFixed(2);
const initials=n=>esc(n.split(' ').map(w=>w[0]).slice(0,2).join('').toUpperCase());
const pic=name=>IMG('room-'+(1+(S.rooms.findIndex(r=>r.name===name)*3)%8));
const roomOf=n=>S.rooms.find(r=>r.name===n);
const plural=(n,w)=>`${n} ${w}${n===1?'':'s'}`;
const vias=['','Choice 1','Choice 2','Choice 3','Any free room','Waiting list'];

/* ---------- cards ---------- */
const canPick=()=>S.open&&S.role!=='office';
function heart(name){if(!canPick())return '';const n=picks.indexOf(name)+1;
  return `<button class="heart${n?' on':''}" data-heart="${name}" aria-label="${n?`Remove ${name}, choice ${n}`:`Add ${name} to my choices`}">${ICON.heart}${n?`<b>${n}</b>`:''}</button>`;}
function cardHTML(r,i,shown){
  const line=S.allocated?(r.beds?(r.who.length?esc(r.who.join(' and ')):`${r.beds} of 2 beds taken`):'Nobody was placed here')
    :r.demand?`Chosen by ${plural(r.demand,'pair')}`:'Nobody has chosen it yet';
  return `<div class="card${shown?' in':''}" data-i="${i}" data-room="${r.name}" tabindex="0" role="button" aria-label="Room ${r.name}"><div class="im" style="background-image:url('${pic(r.name)}')"></div><div class="sh2"></div>
  <span class="price${r.beds?' no':''}">${r.beds?'Taken':'Free'}<em>/2 beds</em></span>${heart(r.name)}
  <div class="meta"><h4>Room ${r.name}</h4><div class="loc">${ICON.pin}${r.wing} Wing, floor ${r.floor}</div><div class="line2">${line}</div></div></div>`;
}
const io=new IntersectionObserver(es=>es.forEach(e=>{if(e.isIntersecting){const c=e.target;c.style.transitionDelay=(+c.dataset.i%4)*.09+'s';c.classList.add('in');setTimeout(()=>c.style.transitionDelay='',1300);io.unobserve(c);}}),{threshold:.12});
function filtered(){return S.rooms.filter(r=>(!wing||r.wing===wing)&&(show==='all'||(show==='free'?!r.beds:picks.includes(r.name))));}
function drawHome(){
  $('#role').textContent=S.role==='guest'?'Guest':S.role==='office'?'Hostel office':S.me.name;
  const list=filtered(),old=new Set($$('.stays .card.in').map(c=>c.dataset.room)),h=(r,i)=>cardHTML(r,i,old.has(r.name));
  $('#roomsH').textContent=(show==='mine'?'My room choices':show==='free'?'Free rooms':wing?'Rooms':'Rooms in all wings')+(wing?` in ${wing} Wing`:'');
  $('#g1').innerHTML=list.slice(0,4).map(h).join('')||`<p class="none">${show==='mine'?'Tap the heart on a room to add it to your choices.':'No room matches. Try another wing.'}</p>`;
  $('#g2').innerHTML=list.slice(4,8).map((r,i)=>h(r,i+4)).join('');
  $('#g3').innerHTML=all?list.slice(8).map((r,i)=>h(r,i+8)).join(''):'';$('#g3').hidden=!all;
  $('#see').hidden=list.length<=8;$('#see').textContent=all?'Show fewer':`See all ${list.length}`;
  $$('.stays .card:not(.in)').forEach(c=>io.observe(c));
  $('#deadL').textContent=S.allocated?'Rooms allocated':S.open?'Closes '+day(S.deadline):'Applications closed';
  $('#wingL').textContent=wing?wing+' Wing':'All wings';
  $('#showL').textContent={all:'Show all',free:'Only free',mine:'My choices'}[show];
  $('#mateL').textContent=S.group&&S.partner?S.partner.name:'Find by name';
}
function togglePick(name){
  if(picks.includes(name))picks=picks.filter(n=>n!==name);
  else if(picks.length===3){toast('You already have three choices. Remove one first.',true);return;}
  else picks.push(name);
  drawHome();if(view)drawView();
  const b=$(`${view?'#detail':'.stays'} [data-heart="${name}"]`);if(b)b.classList.add('pop2');
}

/* ---------- search popovers ---------- */
let month=new Date();
const MN=['January','February','March','April','May','June','July','August','September','October','November','December'];
function drawCal(){
  const y=month.getFullYear(),m=month.getMonth(),first=(new Date(y,m,1).getDay()+6)%7,days=new Date(y,m+1,0).getDate();
  const end=new Date(S.deadline*1000).toDateString(),office=S.role==='office'&&!S.allocated,today=new Date().setHours(0,0,0,0);
  let h=`<h4><button data-mv="-1" aria-label="Previous month">‹</button>${MN[m]} ${y}<button data-mv="1" aria-label="Next month">›</button></h4><div class="g">`+['Mo','Tu','We','Th','Fr','Sa','Su'].map(d=>`<span>${d}</span>`).join('')+'<i></i>'.repeat(first);
  for(let d=1;d<=days;d++){const dt=new Date(y,m,d);let c=dt.toDateString()===end?'s':'';if(!office)c+=' plain';else if(+dt<today)c+=' x';h+=`<button class="${c}" data-day="${+dt}">${d}</button>`;}
  $('#pCal').innerHTML=h+`</div><p class="note">${S.allocated?'Rooms have been allocated.':office?'Pick a day. Applications stay open until the end of it.':S.open?`Applications close on ${day(S.deadline)}.`:'Applications are closed.'}</p>`;
}
function drawPops(){
  const free=w=>S.rooms.filter(r=>(!w||r.wing===w)&&!r.beds).length;
  $('#pWing').innerHTML=['',...new Set(S.rooms.map(r=>r.wing))].map(w=>`<button class="opt${w===wing?' on':''}" data-wing="${w}">${w?w+' Wing':'All wings'}<small>${free(w)} free</small></button>`).join('');
  $('#pShow').innerHTML=[['all','All rooms'],['free','Only free rooms'],['mine','My choices']].map(([k,n])=>`<button class="opt${k===show?' on':''}" data-show="${k}">${n}</button>`).join('');
  if(S.role==='student'){if(!$('#pMate .inp'))$('#pMate').innerHTML=finder('q1');}
  else $('#pMate').innerHTML=`<p class="note" style="margin:0 0 12px">${S.role==='office'?'Only students can invite a roommate.':'Log in to search for students and invite one.'}</p>${S.role==='office'?'':'<button class="btn go" data-do="portal">Log in</button>'}`;
}
const finder=id=>`<label class="lab">Name or USN<input class="inp" id="${id}" data-find autocomplete="off" maxlength="40"></label><ul class="ppl"></ul>`;
let findTurn=0;
async function find(input){
  const turn=++findTurn,q=input.value.trim(),box=input.closest('label').nextElementSibling;
  const r=q?await api('search?q='+encodeURIComponent(q)).catch(()=>[]):[];if(turn!==findTurn)return;
  const no=S.group||S.sent||!S.open;
  box.innerHTML=r.map(p=>person(p,p.taken?'<small>Has a roommate</small>':`<button class="btn go" ${no?'disabled':''} data-post="invite" data-usn="${p.usn}" data-done="Request sent to ${esc(p.name)}">Invite</button>`)).join('')||(q?'<li><small>No student matches that.</small></li>':'');
}
const person=(p,right='')=>`<li><span class="ini">${initials(p.name)}</span><span class="g">${esc(p.name)}<small>${p.usn}, ${esc(p.branch)}</small></span>${right}</li>`;
function closePops(){$$('.pop').forEach(p=>p.classList.remove('open'));}
function selFld(p){$$('.fld').forEach(f=>f.classList.toggle('act',f.dataset.p===p));}
$('#search').addEventListener('click',e=>{
  if(!S)return;const t=s=>e.target.closest(s);let b;
  if(b=t('[data-mv]')){month=new Date(month.getFullYear(),month.getMonth()+ +b.dataset.mv,1);drawCal();return;}
  if(b=t('[data-day]')){const d=new Date(+b.dataset.day);d.setHours(23,59,0,0);closePops();act('office/deadline',{value:Math.floor(d/1000)},'Applications close on '+day(d/1000));return;}
  if(b=t('[data-wing]')){wing=b.dataset.wing;closePops();drawHome();return;}
  if(b=t('[data-show]')){show=b.dataset.show;closePops();drawHome();return;}
  if(t('.pop'))return;
  if(t('#send')){closePops();scrollTo({top:$('#stays').offsetTop-90,behavior:'smooth'});return;}
  const f=t('.fld');if(!f)return;
  const id={wing:'#pWing',show:'#pShow',cal:'#pCal',mate:'#pMate'}[f.dataset.p],open=$(id).classList.contains('open');
  closePops();selFld(f.dataset.p);if(open)return;
  drawPops();month=new Date(S.deadline*1000);drawCal();$(id).classList.add('open');
  const i=$(id+' .inp');if(i)i.focus({preventScroll:true});
});
document.addEventListener('click',e=>{if(!e.composedPath().includes($('#search')))closePops();});

/* ---------- overlay pages ---------- */
const crumb=(...a)=>`<div class="crumb"><a href="#" data-home>Home</a>${a.map(x=>`<i>›</i><span>${x}</span>`).join('')}</div>`;
const cell=(label,value,path)=>`<div><svg viewBox="0 0 24 24">${path}</svg><span><small>${label}</small>${value}</span></div>`;
const P={cal:'<rect x="3.5" y="5" width="17" height="15" rx="2.5"/><path d="M3.5 10h17M8 3v4M16 3v4"/>',pin:'<path d="M12 21s7-6.2 7-11.5A7 7 0 0 0 5 9.5C5 14.8 12 21 12 21z"/><circle cx="12" cy="9.5" r="2.5"/>',
 man:'<circle cx="12" cy="8" r="3.5"/><path d="M5 20c1-3.8 3.7-6 7-6s6 2.2 7 6"/>',bed:'<path d="M3 19v-9M3 15h18v4M21 15v-2a3 3 0 0 0-3-3H3M7 10V7h6v3"/>',up:'<path d="M4 20h16M7 16V9M12 16V4M17 16v-5"/>'};
const FACTS=[['Two beds',P.bed],['Ranked choice','<path d="M9 6h11M9 12h11M9 18h11M4 5v3M3.5 11h2l-2 3h2M3.5 17h2v3h-2"/>'],['Both must agree','<path d="M4 12l5 5L20 6"/>'],
 ['CGPA order',P.up],['One pair per room','<rect x="5" y="10" width="14" height="10" rx="2"/><path d="M8 10V7a4 4 0 0 1 8 0v3"/>'],['Waiting list if full','<circle cx="12" cy="12" r="8.5"/><path d="M12 7v5l3 2"/>']];
function roomPage(){
  const r=roomOf(view.name);if(!r)return '';
  const n=picks.indexOf(r.name)+1,like=S.rooms.filter(x=>x.wing===r.wing&&x!==r).slice(0,4);
  const status=S.allocated?(r.beds?'Taken':'Free'):n?`Choice ${n}`:'Free';
  return `${crumb('Rooms',r.wing+' Wing','Room '+r.name)}
  <div class="dgrid"><div><div class="dmain"><div class="im" style="background-image:url('${pic(r.name)}')"></div>${heart(r.name).replace('>',' style="right:14px;top:14px">')}</div>
   <div class="thumbs3">${['block','campus','twin'].map(k=>`<div style="background-image:url('${IMG(k)}')"></div>`).join('')}</div></div>
   <div class="dinfo"><h1>Room ${r.name}</h1><div class="host"><b>${r.wing} Wing</b> floor ${r.floor}</div>
    <h2>About this room</h2><p class="ab">A two-bed room on floor ${r.floor} of ${r.wing} Wing. Adding it to your choices does not reserve it. Pairs are placed in order of combined CGPA, and each gets its first choice that is still free.</p>
    <div class="book"><div class="pr">${status}<em>${S.allocated?'/2 beds':n?' of 3':'/2 beds'}</em></div>
     <div class="bx">${cell('Wing',r.wing+' Wing',P.pin)}${cell('Applications',S.allocated?'Allocated':S.open?'Close '+day(S.deadline):'Closed',P.cal)}
      ${S.allocated?`<div class="gsel">${cell('Who lives here',r.beds?(r.who.length?esc(r.who.join(' and ')):'Log in to see names'):'Nobody was placed here',P.man).slice(5,-6)}</div>`
      :n?`<div class="gsel"><span style="display:flex;gap:12px"><svg viewBox="0 0 24 24">${P.up}</svg><span><small>Rank among your choices</small>${n} of ${picks.length}</span></span><span class="stp"><button data-rank="-1" aria-label="Move up" ${n===1?'disabled':''}>↑</button><button data-rank="1" aria-label="Move down" ${n===picks.length?'disabled':''}>↓</button></span></div>`:''}</div>
     ${canPick()?`<button class="bnow${n?' done':''}" data-heart="${r.name}">${n?`Added as choice ${n} ✓`:'Add to my choices'}</button>`:''}</div>
    <div class="rate"><div><div class="num">${r.demand}</div><small>${r.demand===1?'pair has':'pairs have'} chosen this room</small></div><button class="rnow" data-do="portal">${S.role==='office'?'Hostel office':'My application'}</button></div>
    <div class="am"><h2>Good to know</h2><div class="amg">${FACTS.map(a=>`<div><svg viewBox="0 0 24 24">${a[1]}</svg>${a[0]}</div>`).join('')}</div></div></div></div>
  <div class="sim"><div class="sh"><h2>Other rooms in ${r.wing} Wing</h2></div><div class="grid">${like.map(x=>cardHTML(x,S.rooms.indexOf(x),true)).join('')}</div></div>`;
}
const inp=(label,name,x='')=>`<label class="lab">${label}<input class="inp" id="f-${name}" name="${name}" required ${x}></label>`;
function doorPage(){
  const f={login:inp('USN','usn','maxlength="15" autocomplete="username"')+inp('Password','password','type="password" maxlength="64" autocomplete="current-password"'),
   register:inp('USN','usn','maxlength="15" autocomplete="username"')+inp('Full name','name','maxlength="47" autocomplete="name"')+`<div class="two">${inp('Branch','branch','maxlength="15"')}${inp('CGPA, out of 10','cgpa','type="number" min="0" max="10" step="0.01"')}</div>`+inp('Password, 6 characters or more','password','type="password" minlength="6" maxlength="64" autocomplete="new-password"'),
   office:inp('Office password','password','type="password" maxlength="64" autocomplete="current-password"')}[door];
  const word={login:'Log in',register:'Create my account',office:'Open the office'}[door];
  return `${crumb(door==='office'?'Hostel office':'My application')}<div class="dgrid"><div><div class="dmain"><div class="im" style="background-image:url('${IMG('campus')}')"></div></div></div>
  <div class="dinfo"><h1>${{login:'Log in to your application',register:'Join the hostel list',office:'Hostel office'}[door]}</h1>
   <div class="tabs" style="margin-top:20px">${[['login','Student'],['register','Register'],['office','Office']].map(([k,n])=>`<button class="${k===door?'on':''}" data-door="${k}">${n}</button>`).join('')}</div>
   <div class="book"><form data-form="${door==='office'?'office/login':door}">${f}<p class="err" role="alert"></p><button class="bnow" style="margin-left:0">${word}</button></form></div>
   ${door==='register'?'':`<p class="note">Sample data to try: ${door==='office'?'office password admin123':'USN 1RV25ME918, password student123'}</p>`}</div></div>`;
}
function headline(){
  const g=S.group,mate=S.partner?esc(S.partner.name):'';
  if(g&&g.room)return [`You are in room ${g.room}`,`${mate?`You share it with ${mate}. `:'You have it to yourself. '}${g.via<4?`This was your choice ${g.via}.`:g.confirmed?'Your three choices were taken, so you got the next free room.':'You had no confirmed choices, so you got the next free room.'}`];
  if(g&&g.waiting)return [`You are number ${g.waiting} on the waiting list`,'Every room went to a pair ranked above you. The office will contact you if one opens up.'];
  if(!S.open)return ['Applications are closed',g?'The office will allocate rooms next. Your result will show here.':'The office will pair you with another student and give you a room if one is free.'];
  if(!g)return S.received.length?[`${esc(S.received[0].name)} wants to share a room`,'Accept to become a pair, or reject the request.']:S.sent?[`Waiting for ${esc(S.sent.name)}`,'They will see your request when they log in.']:['Find a roommate','Invite someone below. If you stay alone, you will be paired automatically after the deadline.'];
  if(S.split==='answer')return [`${mate} wants to separate`,'You stay a pair unless you agree.'];
  if(!g.choices.length)return ['Choose your three rooms',`You and ${mate} are a pair. Now rank three rooms together.`];
  if(!g.confirmed)return S.mine?[`Waiting for ${mate} to confirm`,'Your room choices count once your roommate confirms them.']:[`Confirm the choices ${mate} sent`,'Check the three rooms below. Your place in a tie is set when you confirm.'];
  return ['Your application is complete',`Rooms are allocated after ${day(S.deadline)}, highest combined CGPA first.`];
}
const later=(key,label,path,done,warn)=>sure===key?`<button class="btn bad" data-post="${path}" data-done="${done}">${warn}</button><button class="btn" data-sure="">Keep it</button>`:`<button class="btn" data-sure="${key}">${label}</button>`;
function studentPage(){
  const g=S.group,[h,sub]=headline(),me=S.me,img=g&&g.room?pic(g.room):picks[0]?pic(picks[0]):IMG('twin');
  let mate;
  if(g&&S.partner)mate=`<ul class="ppl">${person(S.partner)}</ul>`+(S.open?`<div class="acts">${S.split==='answer'?`<button class="btn bad" data-post="split/agree" data-done="You are no longer a pair">Agree to separate</button><button class="btn" data-post="split/cancel" data-done="You are still a pair">Stay together</button>`
    :S.split==='asked'?`<small>You asked to separate. Waiting for an answer.</small><button class="btn" data-post="split/cancel" data-done="Request taken back">Take it back</button>`:later('split','Ask to separate','split','Your roommate has to agree','Yes, ask to separate')}</div>`:'');
  else if(g)mate='<p>There was an odd number of students, so you have a room on your own.</p>';
  else mate=(S.sent?`<ul class="ppl">${person(S.sent,`<button class="btn" data-post="drop" data-usn="${S.sent.usn}" data-done="Request cancelled">Cancel request</button>`)}</ul>`:'')
    +(S.received.length?`<ul class="ppl">${S.received.map(p=>person(p,`<button class="btn go" data-post="accept" data-usn="${p.usn}" data-done="You are now a pair with ${esc(p.name)}">Accept</button><button class="btn" data-post="drop" data-usn="${p.usn}" data-done="Request rejected">Reject</button>`)).join('')}</ul>`:'')
    +(S.open&&!S.sent?`<div style="margin-top:14px">${finder('q2')}</div>`:!S.open?'<p>You did not form a pair before applications closed.</p>':'');
  const saved=g?g.choices.join():'',shown=S.open?picks:g?g.choices:[];
  const rooms=`<ul class="ppl">${shown.map((n,i)=>{const r=roomOf(n);return `<li><span class="pic" style="background-image:url('${pic(n)}')"></span><span class="g">${i+1}. Room ${n}<small>${r.wing} Wing, chosen by ${plural(r.demand,'pair')}</small></span>${S.open?`<button class="btn" data-up="${n}" ${i?'':'disabled'} aria-label="Move ${n} up">↑</button><button class="btn" data-heart="${n}">Remove</button>`:''}</li>`;}).join('')}</ul>`;
  const send=!S.open?'':`<div class="acts">${g&&!g.confirmed&&g.choices.length&&!S.mine&&picks.join()===saved?`<button class="btn go" data-post="confirm" data-done="Choices confirmed">Confirm these choices</button>`:''}
    ${g&&picks.length===3&&picks.join()!==saved?`<button class="btn go" data-choices>Send to ${esc(S.partner.name.split(' ')[0])} to confirm</button>`:''}${picks.length<3?`<button class="btn" data-do="rooms">Browse rooms</button>`:''}</div>
    ${!g&&picks.length?'<p class="note">You can send your choices once you have a roommate.</p>':g&&g.confirmed&&picks.join()!==saved?'<p class="note">Sending new choices replaces the confirmed ones, and your roommate has to confirm again.</p>':''}`;
  return `${crumb('My application')}<div class="dgrid"><div><div class="dmain"><div class="im" style="background-image:url('${img}')"></div>${g&&g.room?`<div class="cap2">Your room<b>${g.room}</b></div>`:''}</div></div>
  <div class="dinfo"><h1>${h}</h1><div class="host"><b>${esc(me.name)}</b> ${me.usn}</div><p class="ab">${sub}</p>
   <div class="book"><div class="pr">${g?avg(g.sum):cg(me.cgpa)}<em> ${g&&S.partner?'pair average CGPA':'your CGPA'}</em></div>
    <div class="bx">${cell('Roommate',S.partner?esc(S.partner.name):g?'None':'Not yet',P.man)}${cell('Room',g&&g.room||'Not yet',P.bed)}${cell('Applications',S.allocated?'Allocated':S.open?'Close '+day(S.deadline):'Closed',P.cal)}${cell('Rank',g&&g.rank?`${g.rank}`:'After allocation',P.up)}</div>
    <div class="acts"><button class="btn" data-post="logout" data-done="Logged out">Log out</button></div></div></div></div>
  <div class="cols"><div class="panel"><h2>Your roommate</h2>${mate}</div><div class="panel"><h2>Your room choices</h2>${shown.length?'':`<p>${S.open?'Tap the heart on up to three rooms. The first one is your first choice.':'No choices were sent.'}</p>`}${rooms}${send}</div></div>`;
}

/* ---------- hostel office ---------- */
function officePage(){
  const free=S.rooms.filter(r=>!r.beds).length,wait=S.groups.filter(g=>g.waiting).length,solo=S.students.filter(s=>!s.group).length;
  const title=S.allocated?`${plural(S.groups.length-wait,'group')} placed, ${wait} waiting`:S.open?`Applications are open until ${day(S.deadline)}`:'Ready to allocate';
  const body={allocation:allocationTab,rooms:roomsTab,students:studentsTab,structures:structuresTab}[tab]();
  return `${crumb('Hostel office')}<div class="dinfo"><h1>${title}</h1><div class="host">${plural(S.students.length,'student')}, ${solo} without a roommate, ${free} of ${plural(S.rooms.length,'room')} free</div></div>
  <div class="tabs">${[['allocation','Allocation'],['rooms','Room map'],['students','Students'],['structures','Data structures']].map(([k,n])=>`<button class="${k===tab?'on':''}" data-tab="${k}">${n}</button>`).join('')}<button data-post="logout" data-done="Logged out">Log out</button></div>${body}`;
}
function allocationTab(){
  const rows=[...S.groups].sort((a,b)=>a.rank-b.rank||a.id-b.id),kind={mutual:'Chose each other',auto:'Paired automatically',single:'On their own'};
  return `<div class="book" style="margin-top:0;padding:22px 12px"><div class="acts" style="margin:0">
   ${S.open?'<button class="btn go" data-post="office/close" data-done="Applications closed">Close applications now</button>':''}
   ${!S.open&&!S.allocated?'<button class="btn go" data-post="office/allocate" data-done="Rooms allocated">Allocate rooms</button>':''}
   ${S.allocated?'<button class="btn go" data-post="office/undo" data-done="Allocation undone">Undo allocation</button>':`<button class="btn" data-do="deadline">${S.open?'Change the deadline':'Reopen with a new deadline'}</button>`}
   <a class="btn" href="/api/export.csv" download>Download CSV</a>${sure==='reset'?'<button class="btn bad" data-post="office/reset" data-done="Sample data restored">Yes, erase everything</button><button class="btn" data-sure="">Keep it</button>':'<button class="btn" data-sure="reset">Reset to sample data</button>'}</div></div>
  <div class="wide"><h2>${S.allocated?'Results, in priority order':'Pairs so far'}</h2><div class="tbl"><table><thead><tr>${(S.allocated?['Rank','Students','Average','Room','How','Group']:['Pair','Students','Average','Choices','Confirmed']).map(x=>`<th>${x}</th>`).join('')}</tr></thead><tbody>
  ${rows.map(g=>`<tr>${(S.allocated?[g.rank,esc(g.names.join(' and ')),avg(g.sum),g.room||`Waiting, place ${g.waiting}`,vias[g.via],kind[g.type]]:[g.id,esc(g.names.join(' and ')),avg(g.sum),g.choices.join(', ')||'None yet',g.confirmed?'Yes':'No']).map((x,i)=>`<td class="${i===0||i===2?'n':''}">${x}</td>`).join('')}</tr>`).join('')}</tbody></table></div></div>`;
}
function roomsTab(){
  const wings=[...new Set(S.rooms.map(r=>r.wing))];marked=new Set([...marked].filter(roomOf));
  return `<div class="wide" style="margin-top:0">${wings.map(w=>`<h2>${w} Wing</h2><div class="map">${S.rooms.filter(r=>r.wing===w).map(r=>`<button class="rm${r.beds?' full':''}${marked.has(r.name)?' sel':''}" data-mark="${r.name}" aria-pressed="${marked.has(r.name)}"><b>${r.name}</b>${r.beds?r.who.map(esc).join('<br>'):S.allocated?'Free':r.demand?`${plural(r.demand,'pair')}`:'Free'}</button>`).join('')}</div>`).join('')}
  ${S.allocated?'<p>Undo the allocation to add or remove rooms.</p>':`<p>Select rooms to remove them. A pair that chose a removed room has to choose again. Leave fewer rooms than groups to see the waiting list work.</p>
  <div class="acts"><button class="btn bad" data-remove ${marked.size?'':'disabled'}>Remove ${plural(marked.size,'room')}</button></div>
  <form class="acts" data-form="office/add-room"><label class="lab" style="margin:0">Add a room<input class="inp" id="f-value" name="value" maxlength="4" placeholder="A111" required></label><button class="btn" style="align-self:end;height:42px">Add room</button><p class="err" role="alert"></p></form>`}</div>`;
}
function studentsTab(){
  return `<div class="tbl"><table><thead><tr>${['USN','Name','Branch','CGPA','Group','Roommate'].map(x=>`<th>${x}</th>`).join('')}</tr></thead><tbody>${S.students.map(p=>{const g=S.groups.find(x=>x.id===p.group);
    return `<tr><td>${p.usn}</td><td>${esc(p.name)}</td><td>${esc(p.branch)}</td><td class="n">${cg(p.cgpa)}</td><td class="n">${p.group||'None'}</td><td>${g?esc(S.students.filter(x=>x.group===p.group&&x!==p).map(x=>x.name).join()||'None'):'None'}</td></tr>`;}).join('')}</tbody></table></div>`;
}
function heapSVG(h){
  const d=Math.floor(Math.log2(h.length))+1,W=Math.max(420,66*2**(d-1)),at=i=>{const l=Math.floor(Math.log2(i+1)),n=2**l;return [W*(i+1.5-n)/n,34+l*76];};
  let s='';h.forEach((g,i)=>{const [x,y]=at(i);if(i){const [a,b]=at((i-1)>>1);s=`<path d="M${a} ${b}L${x} ${y}" stroke="#b79c90" stroke-width="2"/>`+s;}
    s+=`<circle cx="${x}" cy="${y}" r="28" fill="#f7d9c6" stroke="#1d1a1c" stroke-width="1.5"/><text x="${x}" y="${y-2}">G${g.id}</text><text x="${x}" y="${y+14}">${cg(g.sum)}</text>`;});
  return `<svg viewBox="0 0 ${W} ${d*76-6}" style="max-width:${W}px" role="img" aria-label="Heap drawn as a tree">${s}</svg>`;
}
function structuresTab(){
  const d=S.ds;if(!d)return '<p>Loading</p>';
  const slot=new Map(d.hash.map(x=>[x.slot,x])),moved=d.hash.filter(x=>x.slot!==x.home),u=d.unpaired,pairs=[];
  for(let i=0,j=u.length-1;i<=j;i++,j--)pairs.push(i===j?[u[i]]:[u[i],u[j]]);
  const nm=i=>esc(d.names[i]),box=(t,p,b)=>`<div class="dsc"><h2>${t}</h2><p>${p}</p>${b}</div>`,ul=a=>a.length?`<ol class="chain">${a.map(x=>`<li>${x}</li>`).join('')}</ol>`:'';
  return `<div class="wide" style="margin-top:0"><p>This is what the C program holds in memory right now. It refreshes by itself.</p>
  ${box('Max heap: priority queue',`Every group, with its CGPA sum. The top group is placed next. Push and pop take O(log P).${u.length&&!S.allocated?' Students without a roommate join when the allocation runs.':''}`,d.heap.length?heapSVG(d.heap):'')}
  ${box('Hash table: finding a USN',`${d.hash.length} students in 257 slots, load factor ${(d.hash.length/257).toFixed(2)}. ${moved.length?`Darker slots hit a collision and moved to the next free slot: ${moved.map(x=>`${x.usn} from ${x.home} to ${x.slot}`).join(', ')}.`:'No collisions right now.'}`,`<div class="slots">${Array.from({length:257},(_,i)=>{const x=slot.get(i);return `<i class="${x?(x.slot!==x.home?'m':'f'):''}" title="Slot ${i}${x?': '+x.usn:''}"></i>`;}).join('')}</div>`)}
  ${box('Adjacency matrix: request graph',d.edges.length?'Each entry is a directed edge that still needs an answer. 1 is an invitation and 2 is a request to separate.':'No request is waiting for an answer.',d.edges.length?`<div class="tbl"><table><thead><tr><th>From</th><th>To</th><th>Value</th></tr></thead><tbody>${d.edges.map(e=>`<tr><td>${nm(e[0])}</td><td>${nm(e[1])}</td><td>${e[2]} (${e[2]===1?'invitation':'separate'})</td></tr>`).join('')}</tbody></table></div>`:'')}
  ${box('Insertion sort and two pointers',u.length?'Students without a roommate, sorted by CGPA. The allocation pairs the two ends and moves inward.':'Every student is in a group.',ul(u.map(x=>`${nm(x.s)} ${cg(x.cgpa)}`))+(pairs.length?`<p style="margin-top:14px">Pairs this will make: ${pairs.map(p=>p.map(x=>cg(x.cgpa)).join(' with ')).join(', ')}.</p>`:''))}
  ${box('FIFO queue: waiting list',d.queue.length?'Groups without a room, first in line first.':'Empty. It fills only when there are more groups than rooms.',ul(d.queue.map((g,i)=>`${i+1}. Group ${g}`)))}
  ${box('Stack: undo',`${plural(d.stack,'snapshot')} on the stack. Each one is a full copy of the database, ${Math.round(d.snapshot/1024)} KB, pushed just before an allocation.`,'')}
  ${box('Linked lists',`One list links all ${plural(d.names.length,'student')} and another links the rooms. Search and the CSV file walk through them.`,'')}</div>`;
}

/* ---------- opening pages, with the shared-element flight for rooms ---------- */
function drawView(){
  if(!view)return;
  if(view.k==='student'&&S.role!=='student'||view.k==='office'&&S.role!=='office')view={k:'door'};
  if(view.k==='door'&&S.role!=='guest')view={k:S.role==='office'?'office':'student'};
  const id=document.activeElement&&document.activeElement.id;
  $('#dwrap').innerHTML={room:roomPage,door:doorPage,student:studentPage,office:officePage}[view.k]();
  if(id&&$('#dwrap #'+id))$('#dwrap #'+id).focus({preventScroll:true});
}
function openView(v){view=v;sure='';closePops();drawView();const D=$('#detail');D.scrollTop=0;D.classList.add('open');nav.classList.add('solid');if(v.k==='office')load(true).catch(()=>{});}
function openRoom(name,cardEl){
  const from=cardEl.getBoundingClientRect();openView({k:'room',name});
  const D=$('#detail'),main=D.querySelector('.dmain');main.style.visibility='hidden';
  requestAnimationFrame(()=>{
    const to=main.getBoundingClientRect(),fly=$('#fly');
    fly.style.backgroundImage=`url('${pic(name)}')`;fly.style.display='block';
    const t0=performance.now(),Dur=900;
    (function f(){const t=Math.min(1,(performance.now()-t0)/Dur),e=ease(t);
      fly.style.left=from.left+(to.left-from.left)*e+'px';fly.style.top=from.top+(to.top-from.top)*e+'px';
      fly.style.width=from.width+(to.width-from.width)*e+'px';fly.style.height=from.height+(to.height-from.height)*e+'px';fly.style.borderRadius=(12-2*e)+'px';
      if(t<1)requestAnimationFrame(f);else{main.style.visibility='visible';fly.style.display='none';}
    })();
  });
  $$('#detail .dinfo>*,#detail .sim').forEach((el,k)=>{el.animate([{transform:'translateY(26px)',opacity:0},{transform:'none',opacity:1}],{duration:900,delay:250+k*70,easing:'cubic-bezier(.16,1,.3,1)',fill:'backwards'});});
}
function closeDetail(){view=null;$('#detail').classList.remove('open');onScroll();}
const down=id=>{if(view)closeDetail();scrollTo({top:$(id).offsetTop-90,behavior:'smooth'});};
const GO={rooms:()=>down('#stays'),how:()=>down('#how'),
  portal:()=>{if(S.role==='guest'&&door==='office')door='login';openView({k:'door'});},
  office:()=>{if(S.role==='student'){toast('Log out first to open the hostel office.',true);return;}door='office';openView({k:'door'});},
  deadline:()=>{closeDetail();scrollTo({top:0,behavior:'smooth'});selFld('cal');month=new Date(Math.max(S.deadline*1000,Date.now()));drawCal();setTimeout(()=>$('#pCal').classList.add('open'),50);}};
document.addEventListener('click',async e=>{
  const t=s=>e.target.closest(s);let b;
  if(t('[data-home]')){e.preventDefault();if(view)closeDetail();else scrollTo({top:0,behavior:'smooth'});return;}
  if(!S)return;
  if(b=t('[data-heart]')){togglePick(b.dataset.heart);return;}
  if(b=t('[data-do]')){GO[b.dataset.do]();return;}
  if(t('#see')){all=!all;drawHome();return;}
  if(b=t('[data-door]')){door=b.dataset.door;drawView();return;}
  if(b=t('[data-tab]')){tab=b.dataset.tab;sure='';load(true).catch(x=>toast(x.message,true));return;}
  if(b=t('[data-sure]')){sure=b.dataset.sure;drawView();return;}
  if(b=t('[data-post]')){const d=b.dataset;b.disabled=true;if(d.post==='logout'){picks=[];door='login';}closePops();$('#pMate').innerHTML='';act(d.post,d.usn?{usn:d.usn}:{},d.done);return;}
  if(t('[data-choices]')){act('choices',{c1:picks[0],c2:picks[1],c3:picks[2]},'Sent to your roommate to confirm');return;}
  if(b=t('[data-up],[data-rank]')){const n=b.dataset.up||view.name,i=picks.indexOf(n),j=i+(b.dataset.up?-1:+b.dataset.rank);if(j>=0&&j<picks.length){[picks[i],picks[j]]=[picks[j],picks[i]];drawHome();drawView();}return;}
  if(b=t('[data-mark]')){if(S.allocated)return;const n=b.dataset.mark;marked.has(n)?marked.delete(n):marked.add(n);drawView();return;}
  if(t('[data-remove]')){const list=[...marked];marked.clear();try{for(const n of list)await api('office/remove-room',{value:n});toast(`Removed ${plural(list.length,'room')}`);}catch(x){toast(x.message,true);}load(true);return;}
  if(b=t('.card'))openRoom(b.dataset.room,b);
});
document.addEventListener('submit',async e=>{
  e.preventDefault();const f=e.target,err=f.querySelector('.err');err.textContent='';
  try{await api(f.dataset.form,new FormData(f));if(f.dataset.form==='office/add-room')toast('Room added');document.activeElement.blur();$('#pMate').innerHTML='';await load(true);$('#detail').scrollTop=f.dataset.form==='office/add-room'?$('#detail').scrollTop:0;}
  catch(x){err.textContent=x.message;}
});
document.addEventListener('input',e=>{if(e.target.matches('[data-find]'))find(e.target);});
addEventListener('keydown',e=>{
  if(e.key==='Escape'){if($$('.pop.open').length)closePops();else if(view)closeDetail();}
  if((e.key==='Enter'||e.key===' ')&&e.target.matches('.card')){e.preventDefault();openRoom(e.target.dataset.room,e.target);}
});
/* Look for changes made by other people, but never while someone is typing. */
setInterval(()=>{const a=document.activeElement;if(document.hidden||(a&&a.tagName==='INPUT')||$$('.pop.open').length)return;load().catch(()=>{});},4000);
load(true).catch(e=>toast(e.message,true));

/* ---------- cursor ---------- */
const C=$('#cur');let cx=-100,cy=-100;
addEventListener('pointermove',e=>{cx=e.clientX;cy=e.clientY;C.style.transform=`translate(${cx}px,${cy}px)`;
  C.classList.toggle('hov',!!e.target.closest('button,a,.card,.thumb,.fld'));});
addEventListener('pointerdown',()=>C.classList.add('down'));
addEventListener('pointerup',()=>C.classList.remove('down'));

