'use strict';
const $=id=>document.getElementById(id), all=sel=>[...document.querySelectorAll(sel)];
const data=JSON.parse($('assets').textContent);
const names=['日常问候','中英混读','日期时间','数字单位','多音字','语音指令','人名地名','系统播报'];
const voices=['男声','明亮女声','柔和女声'];
const groups=[data.cases.map((txt,i)=>[String(i+1).padStart(2,'0'),txt]),data.quality,[
  ['1.00×','这次，三条声线加起来，一共只占103KiB左右。',100],
  ['1.10×','这次，三条声线加起来，一共只占一百零三 K 左右。',110],
  ['1.00×','左右。',100],['1.00×','向右转。',100]
]];
const text=$('text'), seek=$('seek'), wave=$('wave');
const samples={
  intro:'Good morning，早上好。今天重庆多云。我是你的 AI 助理。',
  dialogue:'[01]早上好，今天去哪里？\n[02]我们去重庆银行吧。\n[03]好的，十分钟后见。'
};
let voice=2,speed=1,group=0,index=-1,tab=0,tagMode=false;
let sound=null,ctx=null,gain=null,source=null,offset=0,started=0,frame=0;
let loop=false,job=0,pending=false,intent=false,trioActive=false,delay=0,timer=0,noticeTimer;
let worker,localRender,cache=new Map(),peaks=[];
const tags=/\[0[123]\]|【0[123]】/;
const fmt=t=>{const tenths=Math.round(t*10);return Math.floor(tenths/600)+':'+((tenths%600)/10).toFixed(1).padStart(4,'0');};
const seconds=()=>sound?sound.samples.length/24000:0;
const position=()=>source?Math.min(seconds(),Math.max(0,ctx.currentTime-started)):offset;
const spoken=()=>tagMode?text.value:text.value.replace(/\[0[123]\]|【0[123]】/g,'');
const keyOf=()=>JSON.stringify([spoken(),voice,speed]);
function notify(msg){
  clearTimeout(noticeTimer);$('toast').textContent=msg;$('toast').hidden=false;
  noticeTimer=setTimeout(()=>$('toast').hidden=true,3700);
}
function display(label,running=false) {
  $('state').textContent=label;
  const busy=running||intent;
  const title=busy?'暂停':label==='已暂停'?'继续':'开始朗读';
  $('playBtn').title=title;
  $('playBtn').setAttribute('aria-label',title);
  $('playBtn').disabled=!text.value.trim();
  $('playLabel').textContent=title;
  $('playIcon').setAttribute('href',busy?'#pause':'#play');
  $('stop').disabled=!(busy||source||trioActive||offset);
}
function options() {
  const mixed=tags.test(text.value), active=tagMode&&mixed;
  const current='0'+voice+' '+voices[voice-1];
  for(const btn of all('[data-voice]'))btn.setAttribute('aria-pressed',!tagMode&&!trioActive&&Number(btn.dataset.voice)===voice);
  $('tagMode').setAttribute('aria-pressed',tagMode);
  $('count').textContent=text.value.length+' / 3000';
  $('exampleName').textContent=index<0?'':group===0?names[index]:group===2?'句尾示例':'多音字 · '+groups[group][index][0];
  $('info').textContent=active?'按标签':(trioActive?'连播 · ':'')+current;
  if(active)delete $('info').dataset.now;
  else $('info').dataset.now=voice;
  $('trio').setAttribute('aria-pressed',trioActive);
  $('trioLabel').textContent=trioActive?'停止连播':'三声线连播';
  $('trio').disabled=mixed;
  $('trio').title=mixed?'删除正文中的声线标签后可用':trioActive?'停止连播':'依次播放 01、02、03 声线';
  $('modeNote').textContent=trioActive?'依次播放 01、02、03 声线。连播时暂停单句循环。':
    tagMode?'用 [01]、[02]、[03] 指定说话人。未标记的开头由 '+current+' 朗读。':
    mixed?'全文由 '+current+' 朗读。选择「按标签」恢复分角色朗读。':
    current+'。用 [01]、[02]、[03] 切换声线。';
  for(const b of all('[data-sample]'))b.setAttribute('aria-pressed',text.value===samples[b.dataset.sample]);
  $('clear').disabled=!text.value.length;
}
function statistics(){
  const set=(id,value,unit='')=>{
    const el=$(id);
    el.textContent=sound?value:'—';
    if(sound&&unit){
      const small=document.createElement('small');
      small.textContent=' '+unit;el.append(small);
    }
  };
  const elapsed=sound?.elapsed||0;
  set('spent',elapsed.toFixed(1),'ms');
  set('audioTime',seconds().toFixed(2),'s');
  set('rtf',sound?(elapsed/1000/seconds()).toFixed(4):'');
  set('samples',sound?.samples.length.toLocaleString('en-US'));
  $('seek').disabled=!sound;
  $('save').disabled=!sound;
  $('save').title=sound?'下载 WAV · PCM CRC32 '+sound.crc:'下载 WAV';
}
function measureWave() {
  const box=wave.getBoundingClientRect();
  const ratio=window.devicePixelRatio||1;
  wave.width=Math.round(box.width*ratio);wave.height=Math.round(box.height*ratio);
  const count=Math.max(1,Math.floor(box.width/4));
  const a=sound?.samples;
  peaks=new Array(count).fill(0);
  if(a) {
    const stride=Math.max(1,Math.floor(a.length/200000));
    for(let i=0;i<a.length;i+=stride){
      const b=Math.floor(i*count/a.length);
      peaks[b]=Math.max(peaks[b],Math.abs(a[i]));
    }
    const max=Math.max(1,...peaks);
    peaks=peaks.map(v=>Math.pow(v/max,.73));
  }
  draw();
}
function draw() {
  const now=position(), duration=seconds(), p=duration?now/duration:0;
  const c=wave.getContext('2d'),w=wave.width,h=wave.height,step=w/peaks.length;
  c.clearRect(0,0,w,h);
  c.lineWidth=step*.6;c.lineCap='round';
  for(let i=0;i<peaks.length;i++) {
    const x=(i+.5)*step,len=Math.max(.1,peaks[i]*(h-step)/2);
    c.strokeStyle=x<=p*w?'#78efd0':peaks[i]>.03?'#83aea9':'#487674';
    c.beginPath();c.moveTo(x,h/2-len);c.lineTo(x,h/2+len);c.stroke();
  }
  if(duration){c.fillStyle='#a2ffe2';c.fillRect(Math.max(0,Math.min(w-2,p*w)),0,Math.max(2,step*.45),h);}
  seek.value=Math.round(1000*p);
  seek.setAttribute('aria-valuetext',fmt(now)+' / '+fmt(duration));
  $('pos').textContent=fmt(now);$('duration').textContent=fmt(duration);
}
function tick(){draw();if(source)frame=requestAnimationFrame(tick);}
function enableAudio(){
  if(!ctx) {
    ctx=new AudioContext();gain=ctx.createGain();
    gain.gain.value=Number($('vol').value)/100;gain.connect(ctx.destination);
  }
  if(ctx.state!=='running')ctx.resume().catch(()=>notify('请允许浏览器播放声音。'));
}
function stop() {
  clearTimeout(delay);delay=0;cancelAnimationFrame(frame);
  if(source){
    offset=position();source.onended=null;source.stop();source.disconnect();source=null;
  }
  intent=false;
}
function rewind(){
  stop();trioActive=false;offset=0;
  options();draw();display('已停止');
}
function finish(){
  if(!source)return;
  cancelAnimationFrame(frame);source.disconnect();source=null;
  offset=seconds();draw();intent=false;
  if(trioActive && voice<3){
    intent=true; display('切换中');delay=setTimeout(()=>{delay=0;voice++;refresh(true);},380);
  } else if(loop && !trioActive) {
    intent=true;display('循环中');delay=setTimeout(()=>{delay=0;playReady();},250);
  } else {
    trioActive=false;options();display('播放结束');
  }
}
function playReady(){
  if(!sound)return;
  stop(); if(offset>=seconds()-.002)offset=0;
  try {
    enableAudio();
    if(!sound.buffer){
      const pcm=sound.samples;
      sound.buffer=ctx.createBuffer(1,pcm.length,24000);
      const channel=sound.buffer.getChannelData(0);
      for(let i=0;i<pcm.length;i++)channel[i]=pcm[i]/32768;
    }
    source=ctx.createBufferSource();source.buffer=sound.buffer;source.connect(gain);
    source.onended=finish;started=ctx.currentTime-offset;source.start(0,offset);
    display('播放中',true);tick();
  }catch(e){source=null;display('播放失败');notify('无法启动音频，请使用新版 Chrome 或 Edge。');}
}
function markError(message,show) {
  pending=false;intent=false;trioActive=false;sound=null;options();measureWave();
  statistics();display('无法合成');$('hint').textContent=message;
  if(show)notify(message);
}
function accept({id,key,result,error}) {
  if(id!==job || key!==keyOf())return;
  pending=false;
  if(error){markError(error,intent);return;}
  const ix=data.cases.indexOf(spoken());
  if(ix>=0 && speed===1){
    const ref=data.refs['0'+voice+'-'+ix];
    if(ref[0]!==result.samples.length || ref[1]!==result.crc){
      markError('与基准例句校验值不符',true);return;
    }
  }
  cache.set(key,result);
  while(cache.size>6 || (cache.size>1 && [...cache.values()].reduce((s,r)=>s+r.samples.byteLength,0)>12000000))
    cache.delete(cache.keys().next().value);
  sound=result;offset=0;statistics();measureWave();
  options();if(intent)playReady();else display('准备就绪');
}
// Count the actual render call inside the worker, excluding queue and playback.
function timedRender(render,req){
  const start=performance.now();
  const result=render(req);
  result.elapsed=performance.now()-start;
  return result;
}
function ready(){ $('online').textContent='本地引擎就绪'; }
function fallback(){
  if(worker)worker.terminate();
  worker=null;
  try{
    localRender=createEngine(data);ready();
    if(pending)submit();
  }catch(e){
    $('online').textContent='引擎加载失败';$('online').dataset.err='';
    markError('无法加载本地引擎，请使用新版 Chrome 或 Edge。',true);
  }
}
function makeWorker(){
  const code=$('engine').textContent+'\n'+timedRender.toString()+`
    let render;
    onmessage=({data:d})=>{
      if(d.setup){render=createEngine(d.setup);postMessage({ready:true});return}
      const {id,key,req}=d;
      try{
        const result=timedRender(render,req);
        postMessage({id,key,result},[result.samples.buffer])
      }catch(e){postMessage({id,key,error:e.message})}
    };`;
  const url=URL.createObjectURL(new Blob([code],{type:'text/javascript'}));
  try{
    worker=new Worker(url);
    worker.onmessage=e=>e.data.ready?ready():accept(e.data);
    worker.onerror=e=>{e.preventDefault();fallback()};
    const {wasm,model,voices}=data;
    worker.postMessage({setup:{wasm,model,voices}});
  }catch(e){fallback()}
  finally{URL.revokeObjectURL(url)}
}
function submit(force=false) {
  const id=++job,key=keyOf(),req={text:spoken(),voice,speed};
  pending=true;display('合成中');
  if(!force && cache.has(key)) {accept({id,key,result:cache.get(key)});return;}
  if(worker){worker.postMessage({id,key,req});return;}
  setTimeout(()=>{
    if(id!==job)return;
    try{accept({id,key,result:timedRender(localRender,req)})}
    catch(e){markError(e.message,intent)}
  },0);
}
function refresh(play=false,wait=0,force=false) {
  clearTimeout(timer);stop();job++;pending=false;offset=0;sound=null;statistics();$('hint').textContent='';
  options();measureWave();
  if(!text.value.trim()){
    display('待输入');
    if(play){notify('请先输入要试听的文字。');text.focus();}
    return;
  }
  if(play){enableAudio();intent=true;}
  if(wait){display('准备中');timer=setTimeout(()=>submit(force),wait);}
  else submit(force);
}
function playTrio() {
  if(trioActive){
    rewind();
    return;
  }
  if(!text.value.trim()){notify('请先输入要试听的文字。');text.focus();return;}
  trioActive=true;tagMode=false;voice=1;refresh(true);
}
function toggle() {
  if(source||intent){stop();display('已暂停');draw();return;}
  // Pausing during the gap between voices leaves the next voice queued.
  if(trioActive&&sound&&offset>=seconds()&&voice<3){voice++;refresh(true);return;}
  if(sound){playReady();return;}
  if(pending){enableAudio();intent=true;display('合成中');return;}
  refresh(true);
}
function setSpeed(pct){
  speed=Number(pct)/100;
  $('speed').value=pct;
  $('speedValue').textContent=speed.toFixed(2)+'×';
  $('speed').style.setProperty('--progress',100*(speed-.5)/1.5+'%');
}
function choose(g,i,play){
  if(g===2){
    voice=3;
    setSpeed(groups[g][i][2]);
  }
  group=g;index=i;trioActive=false;tagMode=false;text.value=groups[g][i][1];refresh(play);
}
function step(delta){
  const len=groups[group].length;
  choose(group,index<0?(delta===1?0:len-1):(index+delta+len)%len,true);
}
$('playBtn').onclick=toggle;
$('stop').onclick=rewind;
$('prevBtn').onclick=()=>step(-1);$('nextBtn').onclick=()=>step(1);
$('loop').onclick=()=>{
  loop=!loop;$('loop').setAttribute('aria-pressed',loop);
  notify(loop?'已开启单句循环，连播时暂停循环':'已关闭单句循环');
};
$('trio').onclick=playTrio;
for(const btn of all('[data-mode]'))btn.onclick=()=>{
  tagMode=btn.id==='tagMode';
  if(!tagMode)voice=Number(btn.dataset.voice);
  trioActive=false;
  refresh(!!source||intent);
};
seek.oninput=()=>{
  if(!sound)return;
  const running=!!source;
  stop();offset=seconds()*Number(seek.value)/1000;
  if(running && offset<seconds())playReady();else{display('已暂停');draw();}
};
$('speed').oninput=e=>{
  setSpeed(e.target.value);
  trioActive=false;refresh(!!source||intent,165);
};
$('speedValue').onclick=()=>{setSpeed(100);trioActive=false;refresh(!!source||intent);};
function setVolume(level) {
  $('vol').value=level;
  if(gain)gain.gain.setTargetAtTime(level/100,ctx.currentTime,.01);
  $('vol').style.setProperty('--progress',level+'%');
  $('volValue').textContent=level+'%';
}
$('vol').oninput=e=>setVolume(e.target.value);
$('volValue').onclick=()=>setVolume(100);
$('vol').ondblclick=$('volValue').onclick;
$('speed').ondblclick=$('speedValue').onclick;
$('resetTune').onclick=()=>{setVolume(100);if(speed!==1)$('speedValue').click()};
text.oninput=()=>{trioActive=false;tagMode=tags.test(text.value);index=-1;refresh(false,380)};
$('clear').onclick=()=>{text.value='';text.oninput();text.focus()};
function setText(value){
  text.value=value;
  text.setSelectionRange(0,0);
  text.scrollTop=0;
  index=-1;group=0;trioActive=false;tagMode=tags.test(value);
  refresh();
}
for(const btn of all('[data-sample]'))btn.onclick=()=>setText(samples[btn.dataset.sample]);
for(const btn of all('[data-tag]'))btn.onclick=()=>{
  const at=text.selectionStart, tag='[0'+btn.dataset.tag+']';
  const prev=text.value.slice(0,at).match(/(?:\[0[123]\]|【0[123]】)$/);
  const from=at-(prev?prev[0].length:0);
  if(text.value.length+tag.length-(at-from)>text.maxLength){$('hint').textContent='文本太长，请先缩短。';return}
  text.setRangeText(tag,from,at,'end');text.focus();text.oninput();
};
$('open').onclick=()=>$('file').click();
$('file').onchange=async e=>{
  const file=e.target.files[0];e.target.value='';
  if(!file)return;
  const before=text.value;
  try{
    if(file.size>text.maxLength*4+3)throw Error('文稿超过 3,000 个字符，请分段导入。');
    const bytes=await file.arrayBuffer();
    let value;
    try{value=new TextDecoder('utf-8',{fatal:true}).decode(bytes).replace(/\r\n?/g,'\n')}
    catch{throw Error('请使用 UTF-8 编码的 TXT 文件。')}
    if(value.length>text.maxLength)throw Error('文稿超过 3,000 个字符，请分段导入。');
    if(!value.trim()||value.includes('\0'))throw Error('请输入非空的 UTF-8 纯文本。');
    if(text.value!==before)throw Error('正文已有改动，请重新导入。');
    setText(value);
  }catch(err){$('hint').textContent=err.message||'无法读取 TXT 文件。'}
};
$('about').onclick=()=>$('aboutDlg').showModal();
$('closeAbout').onclick=()=>$('aboutDlg').close();
document.addEventListener('keydown',e=>{
  if(e.isComposing||e.repeat||document.querySelector('dialog[open]'))return;
  if((e.ctrlKey||e.metaKey)&&e.key==='Enter'){e.preventDefault();trioActive=false;refresh(true,0,true);}
  else if(e.code==='Space'&&!e.target.matches('textarea,input') && !e.target.matches('button:focus-visible')){
    e.preventDefault();toggle();
  } else if(e.key==='Escape'){if(source||intent||trioActive)rewind();}
});
let insertPoint=0;
const pron=$('pronDlg'), pinInput=$('pinInput');
$('readCtl').onclick=()=>{
  insertPoint=text.selectionStart;
  const ch=text.value.charAt(insertPoint);
  $('pinChar').textContent=/[\u4e00-\u9fff]/u.test(ch)?ch:'字';
  $('pronHint').textContent='';
  pinInput.value='';
  pron.showModal();
  if(/[\u4e00-\u9fff]/u.test(ch))pinInput.focus();
};
$('pinCtl').onclick=()=>$('readCtl').click();
$('pronClose').onclick=()=>pron.close();
function putControl(tag){
  const lead=text.value.slice(0,insertPoint);
  const prev=lead.match(tag.startsWith('py=')?/\[\*py=[a-zü]+[1-5]\]$/i:
    ['zh','us'].includes(tag)?/\[\*(zh|us)\]$/i:/\[\*(cn|en|num)\]$/i);
  const from=insertPoint-(prev?prev[0].length:0);
  const code='[*'+tag+']';
  if(text.value.length+code.length-(insertPoint-from)>text.maxLength){
    $(pron.open?'pronHint':'hint').textContent='文本太长，请先缩短。';return;
  }
  if(pron.open)pron.close();
  text.setRangeText(code,from,insertPoint,'end');
  text.focus();text.oninput();
}
for(const btn of all('[data-set],[data-quick]'))btn.onclick=()=>{
 if(!pron.open)insertPoint=text.selectionStart;
 const tag=btn.dataset.set||btn.dataset.quick;
 if(!['zh','us'].includes(tag)&&!/^[-+]?[0-9０-９]/.test(text.value.slice(insertPoint))){
   $(pron.open?'pronHint':'hint').textContent='请先选中数字，或将光标放到数字前。';return;
 }
 putControl(tag);
};
$('pinForm').onsubmit=e=>{
 e.preventDefault();
 if(!/[\u4e00-\u9fff]/u.test(text.value.charAt(insertPoint))){
   $('pronHint').textContent='请先选中一个汉字，或将光标放到汉字前。';return;
 }
 putControl('py='+pinInput.value.toLowerCase());
};
function fillList() {
  const query=$('search').value.trim().toLowerCase();
  for(const btn of all('[data-tab]'))btn.setAttribute('aria-pressed',Number(btn.dataset.tab)===tab);
  $('voiceSizeHint').hidden=tab!==2;
  const list=$('examples');list.replaceChildren();
  groups[tab].forEach(([id,s],i)=>{
    if(!(id+' '+s+' '+(tab===0?names[i]:'')).toLowerCase().includes(query))return;
    const b=document.createElement('button'),num=document.createElement('b');
    num.textContent=id;b.append(num,document.createTextNode(s));
    if(group===tab&&index===i)b.className='current';
    b.onclick=()=>{$('libraryDlg').close();choose(tab,i,true);};
    list.append(b);
  });
  if(!list.children.length)list.textContent='没有找到匹配的例句。';
  list.scrollTop=0;
}
function openLibrary(which){
  if(source||intent)toggle();
  tab=which;$('search').value='';fillList();$('libraryDlg').showModal();
  if(matchMedia('(pointer: fine)').matches)$('search').focus();
}
$('library').onclick=()=>openLibrary(group);
$('sample03').onclick=()=>openLibrary(2);
$('dismiss').onclick=()=>$('libraryDlg').close();
for(const dialog of all('dialog'))dialog.onclick=e=>{
  const r=e.currentTarget.getBoundingClientRect();
  if(e.clientX<r.left||e.clientX>r.right||e.clientY<r.top||e.clientY>r.bottom)e.currentTarget.close();
};
for(const btn of all('[data-tab]'))btn.onclick=()=>{tab=Number(btn.dataset.tab);$('search').value='';fillList();};
$('search').oninput=fillList;
function wav(pcm) {
  const head=new ArrayBuffer(44),v=new DataView(head);
  function mark(i,s){for(const c of s)v.setUint8(i++,c.charCodeAt(0));}
  const n=pcm.byteLength;
  mark(0,'RIFF');v.setUint32(4,36+n,true);mark(8,'WAVEfmt ');v.setUint32(16,16,true);
  v.setUint16(20,1,true);v.setUint16(22,1,true);v.setUint32(24,24000,true);
  v.setUint32(28,48000,true);v.setUint16(32,2,true);v.setUint16(34,16,true);
  mark(36,'data');v.setUint32(40,n,true);
  return new Blob([head,pcm],{type:'audio/wav'});
}
$('save').onclick=()=>{
  if(!sound)return;
  const a=document.createElement('a');a.href=URL.createObjectURL(wav(sound.samples));
  const v=tagMode&&tags.test(text.value)?'mix':'0'+voice;
  a.download='LtVoxMini-S3-'+v+'-'+sound.crc+'.wav';
  document.body.append(a);a.click();a.remove();setTimeout(()=>URL.revokeObjectURL(a.href),30000);
};
new ResizeObserver(measureWave).observe(wave);
setSpeed(100);setVolume(100);
makeWorker();if(worker||localRender)setText(samples.intro);
