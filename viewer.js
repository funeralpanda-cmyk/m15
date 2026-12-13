'use strict';
const $ = id => document.getElementById(id);
const canvas = $('sky'), ctx = canvas.getContext('2d', {alpha:false});
const frame = $('frame');
const clamp = (n, a, b) => Math.max(a, Math.min(b, n));
const initial = {x:0.5,y:0.5,z:1,id:102071,heat:false};
const view = {...initial};
const photos = {}, ids = new Map(), catalog = [];
let width, height, dpr, pending = false, large = false;
const reduced = matchMedia('(prefers-reduced-motion: reduce)');
function invalidate() {
  if (!pending) {pending = true; requestAnimationFrame(draw);}
}
function photo(name, path) {
  const img = new Image();
  img.onload = () => {photos[name] = img; invalidate();};
  img.onerror = () => {
    if (name === 'density') { $('density').disabled = true; view.heat=false; mode(false); }
    if (name === 'density'||name === 'sky') notice('画像を取得できませんでした。再読み込みしてください。');
  };
  img.src = 'assets/'+path;
}
function notice(text) {
  $('status').hidden = false;
  $('status').textContent = text;
}
function bound() {
  view.z=clamp(view.z,1,14);
  const lo=.5/view.z;
  view.x=clamp(view.x,lo,1-lo);view.y=clamp(view.y,lo,1-lo);
}
function screen(u,v) {
  return [width*(.5+(u-view.x)*view.z),height*(.5+(v-view.y)*view.z)];
}
function resize() {
  width=canvas.clientWidth; height=canvas.clientHeight;
  dpr=Math.min(devicePixelRatio||1,2);
  canvas.width=Math.round(width*dpr);canvas.height=Math.round(height*dpr);
  invalidate();
}
new ResizeObserver(resize).observe(frame);
resize();
function draw() {
  pending=false;
  const z=view.z, source=view.heat ? photos.density : photos.sky || photos.preview;
  const [left,top]=screen(0,0);
  ctx.setTransform(canvas.width/width,0,0,canvas.height/height,0,0);
  if(source){
    ctx.imageSmoothingQuality = fingers.size?'low':'high';
    ctx.drawImage(source,left,top,width*z,height*z);
    // Crossfade the higher resolution C++ rendering inside the central 42 arcsec.
    if(!view.heat && photos.core && z>3){
      const ratio=42/157, half=ratio/2;
      const edge=half-Math.max(Math.abs(view.x-.5),Math.abs(view.y-.5));
      const mix=clamp((edge*z-.5)*7,0,1);
      if(mix>0) {
        const [x,y]=screen(.5-half,.5-half);
        ctx.globalAlpha=mix;ctx.drawImage(photos.core,x,y,width*z*ratio,height*z*ratio);
        ctx.globalAlpha=1;
      }
    }
  }
  const star=ids.get(view.id);
  if(star){
    const [x,y]=screen(star.x,star.y);
    $('aim').style.left=x+'px';$('aim').style.top=y+'px';
    $('aim').hidden=x<0 || y<0 || x>width || y>height;
  }
  $('mag').value=z.toFixed(1)+'×';
  $('minus').disabled=z<=1;$('plus').disabled=z>=14;
  const unit=[20,10,5,2,1,.5].find(s=>s*z*width/157<Math.max(65,width*.1))||.5;
  $('angle').textContent=unit+'″';
  document.querySelector('.ruler b').style.width=unit*z*width/157+'px';
}
function mode(heat) {
  view.heat=heat && !$('density').disabled;
  $('ir').setAttribute('aria-pressed',!view.heat);
  $('density').setAttribute('aria-pressed',view.heat);
  $('legend').hidden=!view.heat;
  frame.classList.toggle('heat',view.heat);
  $('kind').textContent=(view.heat?'星の面密度':'近赤外線の推定図')+'　/　';
  invalidate();
}
function select(id) {
  const s=ids.get(id);
  if(!s)return;
  view.id=id;
  $('starNo').textContent='#'+s.id;
  $('temp').textContent=s.t.toLocaleString('ja-JP');
  $('rho').textContent=s.rho.toFixed(3);
  $('vMag').textContent=s.v.toFixed(3);
  $('iMag').textContent=s.i.toFixed(3);
  $('tick').style.left=clamp((s.t-2500)/75,0,100)+'%';
  $('largeRead').textContent='#'+s.id+'　'+$('temp').textContent+' K　'+$('rho').textContent+' 個 / 平方秒角';
  for(const b of document.querySelectorAll('[data-star]')) b.setAttribute('aria-pressed',+b.dataset.star===s.id);
  invalidate();
}
function nearest(x,y,touch=false) {
  let best,score=Infinity;
  // Bias taps near star cores toward visible, brighter members at low zoom.
  const limit=touch?18:10;
  for(const s of catalog){
    const dx=(s.x-view.x)*width*view.z+width/2-x;
    if(Math.abs(dx)>limit)continue;
    const dy=(s.y-view.y)*height*view.z+height/2-y;
    const d=Math.hypot(dx,dy);
    if(d>limit)continue;
    const cost=d+(touch?1.45:.85)*clamp(s.i-12,0,12)/Math.sqrt(view.z);
    if(cost<score){score=cost;best=s;}
  }
  if(best)select(best.id);
}
let moving=0;
function stop(){cancelAnimationFrame(moving);}
function jump(x,y,z) {
  stop();
  const start={...view}, now=performance.now();
  function advance(time){
    const t=reduced.matches?1:clamp((time-now)/450,0,1), k=t*t*(3-2*t);
    view.x=start.x+(x-start.x)*k;view.y=start.y+(y-start.y)*k;
    view.z=start.z*(z/start.z)**k;bound();invalidate();
    if(t<1)moving=requestAnimationFrame(advance);
  }
  moving=requestAnimationFrame(advance);
}
function zoom(z,x=width/2,y=height/2) {
  stop(); z=clamp(z,1,14);
  view.x+=(x/width-.5)*(1/view.z-1/z);
  view.y+=(y/height-.5)*(1/view.z-1/z);
  view.z=z;bound();invalidate();
}
function visit(id,z,heat=false){
  const s=ids.get(id);
  if(!s)return;
  select(id);mode(heat);
  jump(id===169912 ? .5 : s.x, id===169912 ? .5 : s.y,z);
  if(frame.getBoundingClientRect().top<0)frame.scrollIntoView({block:'center'});
}
for (const b of document.querySelectorAll('[data-star]')) b.onclick=()=>visit(+b.dataset.star,+b.dataset.mag);
$('compare').onclick=()=>visit(169912,4.4,true);
$('ir').onclick=()=>mode(false);$('density').onclick=()=>mode(true);
$('plus').onclick=()=>zoom(view.z*1.5);$('minus').onclick=()=>zoom(view.z/1.5);
$('reset').onclick=()=>{select(initial.id);jump(.5,.5,1);};
function expand(){
  large=!large;document.body.classList.toggle('expanded',large);
  $('expand').querySelector('use').setAttribute('href',large?'#i-collapse':'#i-expand');
  $('expand').title=large?'元の表示に戻す':'星図を広げる';
  $('expand').setAttribute('aria-label',$('expand').title);
  $('largeRead').hidden=!large;
  for (const el of document.querySelectorAll('header,aside,.section,.caption,footer'))el.inert=large;
  resize();canvas.focus({preventScroll:true});
}
$('expand').onclick=expand;
document.addEventListener('keydown',e=>{if(e.key==='Escape'&&large)expand();});
canvas.addEventListener('keydown',e=>{
  const d=.12/view.z;
  switch(e.key){
    case '+': case '=':zoom(view.z*1.5);break;
    case '-':zoom(view.z/1.5);break;
    case '0':$('reset').click();break;
    case 'Enter':nearest(width/2,height/2,true);break;
    case 'ArrowRight':view.x+=d;break;
    case 'ArrowLeft':view.x-=d;break;
    case 'ArrowUp':view.y-=d;break;
    case 'ArrowDown':view.y+=d;break;
    default:return;
  }
  e.preventDefault();bound();invalidate();
});
canvas.addEventListener('wheel',e=>{
  if((view.z<=1&&e.deltaY>0 || view.z>=14&&e.deltaY<0)&&!large&&!e.ctrlKey)return;
  e.preventDefault();
  zoom(view.z*Math.exp(-clamp(e.deltaY*(e.deltaMode?16:1),-200,200)*.0025),e.offsetX,e.offsetY);
},{passive:false});
const fingers=new Map();
let tap;
function point(e) {
  const r=canvas.getBoundingClientRect();
  return {x:e.clientX-r.left,y:e.clientY-r.top};
}
function gesture(){
  const [p,q]=fingers.values();
  return q ? {x:(p.x+q.x)/2,y:(p.y+q.y)/2,d:Math.max(1,Math.hypot(q.x-p.x,q.y-p.y))} : {...p,d:1};
}
canvas.addEventListener('pointerdown',e=>{
  if(e.button!==0)return;
  stop();canvas.setPointerCapture(e.pointerId);
  fingers.set(e.pointerId,point(e));tap=fingers.size===1?point(e):null;
});
canvas.addEventListener('pointermove',e=>{
  if(!fingers.has(e.pointerId))return;
  const old=gesture();
  fingers.set(e.pointerId,point(e));
  const cur=gesture();
  if(tap && Math.hypot(tap.x-cur.x,tap.y-cur.y)<4)return;
  tap=null;
  zoom(view.z*cur.d/old.d,old.x,old.y);
  view.x-=(cur.x-old.x)/width/view.z;view.y-=(cur.y-old.y)/height/view.z;
  bound();invalidate();
});
function end(e){
  if(!fingers.delete(e.pointerId))return;
  if(e.type==='pointerup' && tap) nearest(tap.x,tap.y,e.pointerType!=='mouse');
  tap=null;invalidate();
}
for(const event of ['pointerup','pointercancel','lostpointercapture'])canvas.addEventListener(event,end);
if (location.protocol==='file:'){
  $('share').querySelector('span').textContent='この眺めの位置をURLに記録';
}
let copied;
$('share').onclick=async()=>{
  $('address').hidden=true;
  const url=new URL(location.href);
  url.hash='';url.search=new URLSearchParams({id:view.id,x:view.x.toFixed(6),y:view.y.toFixed(6),z:view.z.toFixed(4),layer:view.heat?'density':'ir'});
  const span=$('share').querySelector('span');
  if(location.protocol==='file:'){
    url.hash='view='+url.search.slice(1);
    location.hash=url.hash;
    span.textContent='このページをブックマークできます';
    setTimeout(()=>{span.textContent='この眺めの位置をURLに記録';},3000);
    return;
  }
  try {
    await navigator.clipboard.writeText(url.href);
    span.textContent='リンクをコピーしました';
  } catch {
    $('address').hidden=false;$('address').value=url.href;$('address').select();
    span.textContent='下のURLをコピーしてください';
  }
  clearTimeout(copied);copied=setTimeout(()=>{span.textContent='この眺めのリンクをコピー';},3000);
};
async function load(){
  photo('preview','preview.jpg');photo('density','density.png');
  const response=window.localCatalog ? new Response(Uint8Array.from(atob(window.localCatalog), c=>c.charCodeAt(0))) : await fetch('assets/stars.bin');
  const data=new DataView(await response.arrayBuffer());
  if(!response.ok || data.byteLength!==144833*16)throw Error('catalog');
  for(let k=0;k<data.byteLength;k+=16){
    const u=off=>data.getUint16(k+off,true);
    const s={id:data.getUint32(k,true),x:u(4)/65535,y:u(6)/65535,t:u(8),rho:u(10)/1e4,v:u(12)/1e3,i:u(14)/1e3};
    catalog.push(s);ids.set(s.id,s);
  }
  const params=new URLSearchParams(location.hash.startsWith('#view=') ? location.hash.slice(6) : location.search);
  for(const key of ['x','y','z']) if(params.has(key)&&Number.isFinite(+params.get(key)))view[key]=+params.get(key);
  bound();
  select(ids.has(+params.get('id'))?+params.get('id'):initial.id);
  mode(params.get('layer')==='density');
  $('status').hidden=true;
  photo('sky','sky.webp');photo('core','core.webp');
}
load().catch(()=>notice('星表を読み込めませんでした。接続を確認して再読み込みしてください。'));

const steps=[
 ['星表の座標を写す','赤経・赤緯を星団の中心からの角距離に変換し、16° 回転します。白い点が一つの光源です。',59,62],
 ['光に色を与える','V・I 等級から黒体の温度を推定し、近赤外線の3波長の強さを計算。5,500 K を白の基準にして色の違いを引き出します。',148,153],
 ['密集した星の光を重ねる','周囲に広がる光と、星の密度に応じた淡い光を加えます。中心部には青い明かりが残ります。',226,232],
 ['明るい星に光条を描く','3本の軸の両側に伸びる光を加えます。六方向の筋は、望遠鏡で見られる回折を想像した表現です。',171,176]
];
let sourceLines=[], step=0;
const buttons=[...document.querySelectorAll('.steps button')];
function setStage(i){
  step=i;
  const [title,desc,a,b]=steps[i];
  buttons.forEach((btn,n)=>btn.setAttribute('aria-pressed',n===i));
  $('stage').src='assets/step'+(i+1)+'.jpg';$('stage').alt=title;
  $('stepTitle').textContent=title;$('stepText').textContent=desc;
  $('code').textContent=sourceLines.slice(a-1,b).map(line=>line.slice(8)).join('\n');
}
buttons.forEach((btn,i)=>btn.onclick=()=>setStage(i));
(window.localCpp ? Promise.resolve(window.localCpp) : fetch('m15.cpp').then(r=>r.text())).then(t=>{sourceLines=t.split('\n');setStage(step);})
 .catch(()=>$('code').textContent='コードを取得できませんでした。');
