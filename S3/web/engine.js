function createEngine(data) {
  const encode = new TextEncoder();
  function unpack(base64) {
    const s = atob(base64), bytes = new Uint8Array(s.length);
    for (let i=0; i<s.length; i++) bytes[i]=s.charCodeAt(i);
    return bytes;
  }
  const table = Uint32Array.from({length:256}, (_,n)=>{
    for(let bit=0;bit<8;bit++) n=(n>>>1)^((n&1)?0xedb88320:0);
    return n;
  });
  function crc(samples) {
    let n=-1;
    for(const byte of new Uint8Array(samples.buffer,samples.byteOffset,samples.byteLength)) n=table[(n^byte)&255]^(n>>>8);
    return ((~n)>>>0).toString(16).padStart(8,'0');
  }
  let parts,total;
  const errors=['','模型初始化失败','请输入能朗读的文字。','文本过长，请分段试听。','有不支持的字符，请修改后重试。','暂时无法读出这段文字，请检查生僻字或英文拼写。','合成失败，请更换文本。','单段音频超过 5 分钟，请分段试听。'];
  const module = new WebAssembly.Module(unpack(data.wasm));
  const api = new WebAssembly.Instance(module,{env:{pcm(p,n){
    if(total+n>24000*300)return 1;
    parts.push(new Int16Array(api.memory.buffer,p,n).slice());
    total+=n; return 0;
  }}}).exports;
  const heap=new Uint8Array(api.memory.buffer), model=unpack(data.model);
  heap.set(model,api.model_ptr());
  if(data.voices.length!==3)throw Error(errors[1]);
  let ptr=api.voices_ptr(), size=0;
  for(const encoded of data.voices){
    const bytes=unpack(encoded);
    if(!bytes.length || (size && size!==bytes.length))throw Error(errors[1]);
    size=bytes.length;heap.set(bytes,ptr);ptr+=size;
  }
  if(api.start(model.length,size))throw Error(errors[1]);
  return function render({text,voice,speed}){
    parts=[]; total=0;
    let priority="";
    const pieces=text.split(/(\[0[123]\]|【0[123]】)/g);
    for(let i=0;i<pieces.length;i++) {
      if(i%2){voice=Number(pieces[i][2]);continue;}
      const run=pieces[i].replace(/^[ \t\r\n]+/,'');
      if(!run)continue;
      if (/^(?:\[\*(?:zh|us)\]\s*)+$/i.test(run)){
        priority=run.trim().slice(-5);
        continue;
      }
      const bytes=encode.encode(priority+run);
      for (const tag of run.matchAll(/\[\*(zh|us)\]/ig)) priority=tag[0];
      if(bytes.length>12288) throw Error(errors[3]);
      heap.set(bytes,api.text_ptr());
      const rc=api.say(bytes.length,Number(voice),Math.round(speed*65536));
      if(rc)throw Error(errors[-rc]||'合成出错，请换一句试试。');
    }
    if(!total)throw Error(errors[2]);
    const samples=new Int16Array(total);
    let off=0;
    for(const p of parts){samples.set(p,off);off+=p.length;}
    parts=[];
    return {samples,crc:crc(samples)};
  };
}
