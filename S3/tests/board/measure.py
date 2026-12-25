"""Reset the already flashed ESP32-S3, record and validate its single-core benchmark."""
import argparse
import csv
import json
import time
from pathlib import Path

def decode(lines,profile=False,quality=False):
    """Validate the same complete log the hardware capture writes."""
    results=[]
    started=False
    expected="BENCH model=FAST cores=1 mhz=240 psram=8388608 rate=24000"
    for raw in lines:
        line=raw.strip()
        if line.startswith("BENCH "):
            if started or line!=expected: raise RuntimeError("Unexpected benchmark header: "+line)
            started=True
        elif line.startswith("CASE "):
            if not started: raise RuntimeError("Case before benchmark header")
            results.append(line)
        elif line=="BOARD PASS":
            if not started: raise RuntimeError("Missing benchmark header")
            return validate(results,profile,quality)
    raise RuntimeError("No completion marker")

def run(name,out,profile=False,quality=False):
    import serial
    out.parent.mkdir(parents=True, exist_ok=True)
    lines = []
    with serial.Serial(port=None, baudrate=115200, timeout=0.35) as port, out.open('w', encoding='utf8') as log:
        port.port=name
        port.dtr=port.rts=False
        port.open()
        port.rts=True
        time.sleep(0.12)
        port.reset_input_buffer()
        port.rts=False
        deadline=time.monotonic()+(360 if quality else 180)
        while time.monotonic()<deadline:
            line=port.readline().decode("utf-8","replace").strip()
            if not line: continue
            print(line,file=log,flush=True)
            if line.startswith(("MEM ","BENCH ","WARM ","BOARD ","E (")): print(line,flush=True)
            lines.append(line)
            if line=="BOARD PASS": break
            if any(m in line for m in ["Guru Meditation","Brownout","abort()","assert failed","watchdog got triggered","ESP_ERROR_CHECK failed"]):
                time.sleep(.5)
                print(port.read_all().decode('utf8','replace'),file=log)
                raise RuntimeError(line)
        else: raise TimeoutError("No completion marker, see "+str(out))
    decode(lines,profile,quality)

def validate(results,profile=False,quality=False):
    if quality:
        with Path(__file__).with_name("quality-independent.csv").open(encoding="utf-8-sig") as fp:
            locked = [row for row in csv.DictReader(fp) if row["suite"] == "CN6"]
        if len(locked) != 280:
            raise ValueError("Expected the 280-sentence CN6 corpus")
        golden = {f"02-{i}": [int(r["samples"]), r["crc32"]] for i,r in enumerate(locked)}
    else:
        golden = json.loads(Path(__file__).with_name('fast.json').read_text(encoding='utf8'))
        if set(golden) != {f"{v:02}-{i}" for v in (1, 2, 3) for i in range(8)}:
            raise ValueError("Expected eight cases for each of three voices")
    actual={}
    for line in results:
        fields=dict(s.split('=',1) for s in line.split()[1:])
        key=tuple(int(fields[k]) for k in ('ram','voice','id'))
        if key in actual:raise RuntimeError("Duplicate result")
        n=int(fields['samples'])
        if n<=0 or n%256 or not 0<int(fields["first"])<=int(fields["us"]):
            raise RuntimeError("Invalid measurement: "+line)
        expected = golden.get(f"{key[1]:02}-{key[2]}")
        if [n, fields['crc']] != expected:
            raise RuntimeError(f"FAST reference mismatch {key}: {line}, expected {expected}")
        actual[key]=fields
    count = 280 if quality else 8
    voices = [2] if profile or quality else [1,2,3]
    if len(actual) != 2 * count * len(voices): raise RuntimeError("Unexpected case count")
    for ram in [0,1]:
        for voice in voices:
            rows=[actual[ram,voice,i] for i in range(count)]
            for i,row in enumerate(rows):
                for key in ('samples','crc'):
                    if row[key]!=actual[0,voice,i][key]:raise RuntimeError(f"Mismatch voice={voice} id={i}")
            samples=sum(int(d['samples']) for d in rows)
            us=sum(int(d['us']) for d in rows)
            first=[int(d['first'])/1000 for d in rows]
            print(f"ram={ram} v={voice} n={samples} us={us} rtf={us*0.024/samples:.5f} first_ms={min(first):.2f}..{max(first):.2f}")
if __name__=='__main__':
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('port',nargs='?')
    ap.add_argument('--input',type=Path,help='validate a saved log without a device')
    ap.add_argument('--log', type=Path, default=Path(__file__).resolve().parents[2] / 'build/fast.log',
                    help='save serial output (default: build/fast.log)')
    group=ap.add_mutually_exclusive_group()
    group.add_argument('--profile',action='store_true',help='expect only the 02 profiling corpus')
    group.add_argument('--quality',action='store_true',help='expect the 280-sentence CN6 suite')
    args=ap.parse_args()
    if bool(args.input)==bool(args.port):
        ap.error("supply either a port or --input LOG")
    if args.input:
        with args.input.open(encoding="utf-8-sig",errors="replace") as stream:
            decode(stream,args.profile,args.quality)
    else:
        run(args.port,args.log,args.profile,args.quality)
