"""Exercise the ESP32-C3 flash image via Espressif RISC-V QEMU. Does not open a hardware port."""
from pathlib import Path
import sys,re,json,subprocess,shutil,tempfile,threading,os
root=Path(__file__).resolve().parents[1]
build=root/(sys.argv[1] if len(sys.argv)>1 else 'build')
exe=shutil.which('qemu-system-riscv32')
assert exe,'add Espressif qemu-system-riscv32 to PATH'
image=bytearray(b'\xff'*4194304)
for line in (build/'flash_args').read_text().splitlines()[1:]:
    address,file=line.split()
    blob=(build/file).read_bytes()
    off=int(address,0)
    assert off+len(blob)<=len(image)
    image[off:off+len(blob)]=blob
results={}
def exchange(s='',text=None):
    if s:p.stdin.write((s+'\n').encode());p.stdin.flush()
    lines=[];sent=0
    while True:
        line=p.stdout.readline()
        if not line:raise RuntimeError('\n'.join([x for x in lines if not re.match(r'^3[fc][a-f0-9]{6}:',x)][-36:]))
        v=line.decode('utf8','replace').strip()
        if v.startswith('PULL '):
            n=int(v.split()[1]);assert n<=96 and sent+n<=len(text)
            p.stdin.write(text[sent:sent+n]);p.stdin.flush();sent+=n
        elif v.startswith('READY'):
            if text is not None:assert sent==len(text)
            return lines
        else:lines.append(v)
def run(name,text,expect_err=False):
    data=text.encode()
    lines=exchange('/test '+str(len(data)),data)
    if expect_err:
        assert any(x.startswith('ERR ') for x in lines),lines
        print('Rejected',name,flush=True);return
    pcm=next((x for x in lines if x.startswith('PCM ')),None)
    assert pcm,lines[-10:]
    fields={k:v if k=='crc32' else int(v) for k,v in re.findall(r'(\w+)=(\w+)',pcm)}
    assert fields['samples']>0 and fields['samples']%256==0 and fields['first_us']>0,pcm
    fields.update(text=text)
    if not name.startswith(('S3-','CN6-','board-')):print(name,pcm,flush=True)
    results[name]=fields
with tempfile.TemporaryDirectory() as folder:
    (Path(folder)/'flash.bin').write_bytes(image.ljust(16*1024*1024,b'\xff'))
    args=[exe,'-machine','esp32c3','-drive','file=flash.bin,if=mtd,format=raw','-display','none','-monitor','none','-serial','stdio','-no-reboot','-icount','shift=0,align=off,sleep=off']
    with subprocess.Popen(args,cwd=folder,stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,creationflags=getattr(subprocess,'CREATE_NO_WINDOW',0)) as p:
        timer=threading.Timer(480,p.kill);timer.start()
        try:
            boot=exchange()
            title=next(l for l in boot if l.startswith('LtVoxMini'))
            if '--consumer' in sys.argv:
                ok=next((l for l in boot if l.startswith('SELFTEST PASS ')),None)
                assert ok,boot[-3:]
                print(title,ok)
                traces={}
                for line in boot:
                    if not line.startswith('TRACE '):continue
                    _,name,speed,n,crc,hexdata=line.split()
                    assert len(hexdata)==int(n)*4
                    delta=[int(hexdata[i:i+4],16) for i in range(0,len(hexdata),4)]
                    traces[name+'-'+speed]={'crc32':crc,'delta_us':delta}
                    print(name,speed,n,crc,'first',delta[0],'max_after_first',max(delta[1:]))
                assert set(traces)=={n+'-'+v for n in ('dialogue','weather') for v in ('50','100','200')}
                (build/'traces.json').write_text(json.dumps(traces),'utf8')
                sys.exit(0)
            print(title,build.name,(build/'LtVoxMini.bin').stat().st_size,flush=True)
            quality='--quality' in sys.argv
            english='--english' in sys.argv
            tuning='--tuning' in sys.argv
            if tuning:
                tests=json.loads((root/'tests/tuning.json').read_text(encoding='utf8'))
                for k,txt in tests.items():
                    if k.startswith('speed'):
                        speed=k[5:]
                        assert 'SPEED '+speed in exchange('/speed '+speed)
                    run(k,txt)
                    if k.startswith('speed'):
                        assert 'SPEED 100' in exchange('/speed 100')
                for a,b in [('wifi','wifi_dash'),('wifi','wifi_nonbreak'),
                            ('wifi','wifi_lower'),('wifi_case','wifi_joined'),
                            ('grouped','plain'),('spaces','plain')]:
                    assert all(results[a][field]==results[b][field] for field in ('samples','crc32')),(a,b)
                # Explicit punctuation keeps its own pause frames.
                assert results['manual_zh']['samples'] > results['phone2']['samples']
            elif english:
                tests=json.loads((root/'tests/english.json').read_text(encoding='utf8'))
                for k,txt in tests.items():run(k,txt)
                for a,b in [('amd','letters'),('mixed','mixed_letters'),('wide','letters'),
                            ('lower','letters'),('title','letters'),('possessive','curly'),
                            ('battery','battery_words'),('dotted','letters'),
                            ('prediction','prediction_lower'),('mini','mini_lower'),
                            ('project','project_split')]:
                    assert all(results[a][field]==results[b][field] for field in ('samples','crc32')),(a,b)
            elif quality:
                tests=json.loads((root/'tests/quality.json').read_text(encoding='utf8'))
                for k,txt in tests.items():run(k,txt)
            else:
                for v in [2,1,3]:run('hello%d'%v,'[0%d]你好，Hello.'%v)
                for name in ('three-voices','dialogue'):
                    run(name,(root/'examples'/(name+'.txt')).read_text(encoding='utf8').strip())
                run('words','【03】音乐会延迟了，主帅乐进下令进攻，银行还没开业，你说行就行。')
                run('units','[02]调频98.6MHz，电量85%，支付宝到账123.52元。')
                for speed in [50,200]:
                    assert 'SPEED '+str(speed) in exchange('/speed '+str(speed))
                    run('speed'+str(speed),'[01]轻语测试。')
                exchange('/speed 100')
                run('bad','[04]你好',True)
                run('tag','[03][*zh]FF261213264865，[＊cn]32，加[*num]32。[*us]Test 10.'.replace('＊','*'))
                run('pin','[02]银[*py=hang2]行，[*py=lü4]绿，[*py=bei1]背上书包。')
                run('invalid','[*py=zzzz9]行',True)
                run('weather',(root/'examples/weather.txt').read_text(encoding='utf8').strip())
                if '--s3' in sys.argv:
                    tests=json.loads((root/'tests/s3.json').read_text(encoding='utf8'))
                    failed=[]
                    for i,(k,v) in enumerate(tests.items()):
                        try:run('S3-'+k,'[02]'+v)
                        except AssertionError as e:failed.append((k,str(e)[:130]))
                    print('S3 total',len(tests),'failed',failed)
                    if failed:
                        (build/'failures.json').write_text(json.dumps(failed,ensure_ascii=False),encoding='utf8')
                        raise RuntimeError(f'{len(failed)} cases failed')
            report={'boot':title,'app':(build/'LtVoxMini.bin').stat().st_size,'cases':results}
            (build/('tuning.json' if tuning else 'english.json' if english else 'quality.json' if quality else 'results.json')).write_text(json.dumps(report,ensure_ascii=False,indent=2),encoding='utf8')
            print('PASS',len(results),flush=True)
        finally:
            timer.cancel();p.kill();p.wait()
