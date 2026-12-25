// Run the same engine embedded in the offline page against the board fixtures.
const fs=require('node:fs'),path=require('node:path'),vm=require('node:vm'),assert=require('node:assert/strict');
const read=p=>fs.readFileSync(path.join(__dirname,'..',p),'utf8').replace(/^\ufeff/,'');
const html=read('dist/LtVoxMini-S3.html');
// A duplicate SVG symbol can shadow a range control in getElementById.
// Check the shipped document separately from the engine's numeric API.
{
  const markup=html.replace(/(<script\b[^>]*>)[\s\S]*?<\/script>/gi,'$1</script>');
  const ids=new Map();
  for(const [tag] of markup.matchAll(/<[a-z][^>]*>/gi)){
    const id=/\sid\s*=\s*["']([^"']+)["']/i.exec(tag)?.[1];
    if(!id)continue;
    assert.ok(!ids.has(id),'Duplicate document ID: '+id);
    ids.set(id,tag);
  }
  for(const id of ['speed','pitch','pause','vol']){
    const tag=ids.get(id)||'';
    assert.match(tag,/^<input\b/i,id+' must be an input');
    assert.match(tag,/\stype\s*=\s*["']range["']/i,id+' must be a slider');
    const value=/\svalue\s*=\s*["']([^"']+)["']/i.exec(tag)?.[1];
    assert.equal(Number(value),id==='pitch'?0:100,id+' default');
  }
  console.log('Unique document IDs and four range inputs passed');
}
assert.ok(html.includes("Carnegie Mellon University") && html.includes("CMUdict-LICENSE.txt") && html.includes("Apache License"));
const notices='components/ltvox_mini/licenses/';
const required=['Apache-2.0.txt','CMUdict-LICENSE.txt','CN6-NOTICE.txt','LtVox-NOTICE.txt','ORIGIN.md','PYPINYIN.txt'];
const actual=fs.readdirSync(path.join(__dirname,'..',notices)).sort();
assert.deepEqual(actual,required);
const escapeText=t=>t.replace(/\r\n?/g,'\n').replace(/&/g,'&amp;').replace(/</g,'&lt;').replace(/>/g,'&gt;');
const all=required.map(name=>name+'\n\n'+read(notices+name)).join('\n\n');
assert.ok(html.replace(/\r\n?/g,'\n').includes('<pre>'+escapeText(all)+'</pre>'),'Embedded source and license notices');
const data=JSON.parse(html.match(/<script id="assets" type="application\/json">([^<]+)<\/script>/)[1]);
assert.deepEqual(Object.keys(data).sort(), ['cases','model','quality','refs','voices','wasm']);
assert.ok(WebAssembly.validate(Buffer.from(data.wasm, 'base64')), 'WASM module');
assert.equal(data.voices.length,3);
const checkAsset=(file, encoded)=>{
  const source=fs.readFileSync(path.join(__dirname,'../components/ltvox_mini/models/',file));
  assert.ok(source.equals(Buffer.from(encoded,'base64')),file+' embedded data');
};
checkAsset('voice.s64',data.model);
data.voices.forEach((value,i)=>checkAsset('fast/0'+(i+1)+'.lva',value));
assert.equal(data.cases.length,8);
assert.equal(data.quality.length,280);
const refs=JSON.parse(read('tests/board/fast.json'));
assert.equal(Object.keys(refs).length,24);
assert.deepEqual(data.refs,refs,'Embedded reference');
const rows=read('tests/board/quality-independent.csv').trim().split(/\r?\n/).slice(1).map(line=>{
  const m=/^([^,]+),([^,]+),("(?:[^"]|"")*"|[^,]*),(\d+),([\da-f]{8}),/i.exec(line);
  assert.ok(m,'Invalid reference row: '+line);
  const [,suite,id,field,n,crc]=m;
  const text=field.startsWith('"')?field.slice(1,-1).replace(/""/g,'"'):field;
  return {suite,id,text,n:Number(n),crc};
});
const board=rows.filter(r=>r.suite==='board');
const cn6=rows.filter(r=>r.suite==='CN6');
assert.deepEqual(data.cases,board.map(row=>row.text));
assert.deepEqual(data.quality,cn6.map(row=>[row.id,row.text]));
console.log('Embedded assets, references, text and notices passed');
const render=vm.runInNewContext(html.match(/<script id="engine">([\s\S]*?)<\/script>/)[1]+'\ncreateEngine',{atob,TextEncoder})(data);
for(const voice of [1,2,3])data.cases.forEach((text,i)=>{
   const got=render({text,voice,speed:1});
   const pcm=[got.samples.length,got.crc];
   assert.deepEqual(pcm,refs['0'+voice+'-'+i],'Voice '+voice+' example '+i);
   if(voice===2)assert.deepEqual(pcm,[board[i].n,board[i].crc],'Board example '+i);
});
console.log('Board references passed',data.cases.length*3);
for(const {text,id,n,crc} of cn6){
  const got=render({text,voice:2,speed:1});
  assert.ok(got.samples.length>0 && got.samples.some(x=>x), id);
  assert.deepEqual([got.samples.length,got.crc],[n,crc],id);
}
console.log('CN6 references passed',cn6.length);

for(const [x,y] of [['[*cn]32','三十二'],['[*num]32','三二'],['[*en]10','ten'],['[*us]10','ten'],['银[*py=hang2]行','银行'],['[*us]10[03]10','[*us]10[03][*us]10'],['[*us][03]10','[03][*us]10'],['[*py=bei1]背','杯']]){
 const test=text=>render({text,voice:2,speed:1}).crc;
 assert.equal(test(x),test(y),x);
}
console.log('tag checks passed');

// A live edit maps the section being heard to the same acoustic token in a
// separately rendered utterance. Keep both the samples and that mapping honest.
{
  const request = {text:'早上好，今天去银行，明天去重庆。', voice:2, speed:1};
  const base = render(request);
  const samePCM = (a,b)=>assert.equal(Buffer.compare(Buffer.from(a.samples.buffer),
                                                     Buffer.from(b.samples.buffer)),0);
  samePCM(base,render({...request,pitch:0,pause:1}));
  for(const pitch of [-5,5]){
    const moved = render({...request,pitch});
    assert.equal(moved.samples.length,base.samples.length);
    assert.notEqual(moved.crc,base.crc);
    assert.deepEqual(moved.anchors,base.anchors);
  }
  assert.ok(render({...request,pause:.1}).samples.length < base.samples.length);
  assert.ok(render({...request,pause:3}).samples.length > base.samples.length);
  for(const voice of [1,2,3]){
    const phone = {text:'13800138000',voice,speed:1};
    const joined = render(phone);
    samePCM(joined,render({...phone,pause:.1}));
    samePCM(joined,render({...phone,pause:3}));
  }
  const text = '[01]早上好，欢迎光临。【02】Take a seat, please.[03]'+ '请'.repeat(193)+'。';
  let count;
  for(const [speed,pitch,pause] of [[1,0,1],[.5,-5,.1],[2,5,3],[1.1,2,.52]]){
    const {samples,anchors} = render({text,voice:1,speed,pitch,pause});
    assert.equal(anchors[0],0);
    assert.equal(anchors.at(-1),samples.length);
    assert.ok(anchors.length>193 && anchors.every((n,i)=>n%256===0 && (!i||n>=anchors[i-1])));
    if(count!==undefined)assert.equal(anchors.length,count);
    count=anchors.length;
  }
  // Rendering with defaults again must clear all previous settings.
  samePCM(base,render(request));
  console.log('Pitch, timed pauses, telephone joins and cross-segment anchors passed');
}
 
// Compare the actual encoded PCM of a spelling with its explicit letter names.
{
 const say=text=>render({text,voice:2,speed:1}).samples;
 for(const [name,forms] of [
   ['L T Vox',['LtVox']],['L T Vox Mini',['LtVoxMini']],['open G L',['OpenGL']],
   ['thirty five',['[*en]35']],['nineteen',['[*en]19']],
   ['A M D',['AMD','amd','Amd','A.M.D.','a.m.d.','ＡＭＤ']],
   ['I B M',['IBM','ibm']], ['H P',['HP','hp']], ['M S I',['MSI']],
   ['我用A M D处理器。',['我用AMD处理器。','我用ＡＭＤ处理器。']],
   ['A M D sixty four',['AMD64','amd64']],
   ["AMD's",['AMD’s']], ['NVIDIA',['Nvidia']], ['Ryzen',['RYZEN']],
   ['H T T P S',['https']],
   ['13800138000',['１３８００１３８０００','138 0013 8000','138-0013-8000']],
   ['WiFi',['Wi-Fi','wi-fi','WI-FI','Wi‑Fi','Wi‐Fi','Ｗｉ－Ｆｉ']],
   ['打开WiFi6网络',['打开Wi-Fi6网络','打开Ｗｉ－Ｆｉ６网络']]
 ]){
   const expected=say(name);
   for(const form of forms)assert.deepEqual(say(form),expected,form);
 }
 console.log('English spelling checks passed');
}

const ends=[
  {
    "text": "这次，三条声线加起来，一共只占103KiB左右。",
    "voice": 3,
    "speed": 1,
    "count": 120320,
    "crc": "e6e889d3"
  },
  {
    "text": "这次，三条声线加起来，一共只占一百零三 K 左右。",
    "voice": 3,
    "speed": 1.1,
    "count": 109056,
    "crc": "ef3a353c"
  },
  {
    "text": "左右。",
    "voice": 3,
    "speed": 1,
    "count": 15616,
    "crc": "d322e0b9"
  }
];
for(const row of ends){const got=render(row);assert.deepEqual([got.samples.length,got.crc],[row.count,row.crc],row.text)}
console.log("03 ending checks passed",ends.length);

{
 for(const speed of [.5,1,1.1,2]){
  const text='左右。',voices=[1,3,2,3,1];
  const seq=voices.map(voice=>render({text,voice,speed}).samples);
  const concat=new Int16Array(seq.reduce((n,s)=>n+s.length,0));
  let p=0;for(const samples of seq){concat.set(samples,p);p+=samples.length}
  const stream=render({text:voices.map(v=>'[0'+v+']'+text).join(''),voice:2,speed});
  assert.deepEqual(Buffer.from(stream.samples.buffer),Buffer.from(concat.buffer),'Mixed tags '+speed);
 }
}
console.log('Same-text tag switching passed at four speeds');

// Each half contains 98 Mandarin syllables with an onset and a final.
// Both halves fit on their own. The combined span exceeds 384 tokens,
// forcing the C frontend to split at the first full stop. The language
// marker and the five ASCII bytes that start the second half are equal
// in size, so the natural half-length split is at that same full stop.
{
 const line='今天天气特别好'.repeat(14)+'，AMD and Sony。';
 const a='[*us]'+line,b='3210 '+line;
 const parts=[[1,a],[1,'[*us]'+b],[3,'[*us]32左右。'],[2,'[*us]10，Wi-Fi。'],[1,'[*us]AMD。']];
 const pieces=parts.map(([voice,text])=>Buffer.from(render({voice,text,speed:1.5}).samples.buffer));
 const mixed=render({speed:1.5,voice:2,text:'[01]'+a+b+'【03】32左右。[02]10，Wi-Fi。[01]AMD。'});
 assert.deepEqual(Buffer.from(mixed.samples.buffer),Buffer.concat(pieces),'Split, language and voice routing');
 console.log('Long mixed-language split passed',mixed.samples.length,mixed.crc);
}
