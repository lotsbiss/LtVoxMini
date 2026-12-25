"""Compare input text, sample counts and PCM CRC32 between C3 builds."""
from pathlib import Path
import argparse
import json
import statistics

root = Path(__file__).resolve().parents[1]
ap = argparse.ArgumentParser()
ap.add_argument("dirs", nargs="*", default=["build","build_lite"])
suite = ap.add_mutually_exclusive_group()
suite.add_argument("--quality", action="store_true")
suite.add_argument("--english", action="store_true")
suite.add_argument("--tuning", action="store_true")
args = ap.parse_args()
report = "tuning.json" if args.tuning else "english.json" if args.english else "quality.json" if args.quality else "results.json"
files = [root / d / report for d in args.dirs]
data = [json.loads(f.read_text('utf8')) for f in files]
base = data[0]['cases']
if len(data) < 2:
    ap.error("Supply at least two build directories")
for k, x in zip(args.dirs, data):
    if not x["boot"].startswith("LtVoxMini C3 CN7-quick 24000 Hz "):
        raise ValueError("Unexpected C3 boot line: " + x["boot"])
    items = x["cases"]
    assert len(items) >= 12 and items.keys() == base.keys()
    for key, t in items.items():
        assert t["samples"] > 0 and t["samples"] % 256 == 0
        assert all(t[r] == base[key][r] for r in ("samples","text","crc32")), (key, k)
    print(k,x['boot'],'app',x['app'],'minstack',min(t['stack'] for t in items.values()))
    groups = ['CN6-','board-','all'] if args.quality else ['three-voices','dialogue','weather','S3-','all']
    for name in groups:
        rows = [v for key,v in items.items() if key.startswith(name) or name=='all']
        if not rows:
            continue
        duration = sum(t['samples'] for t in rows)/24000
        synth = sum(t['synth_us'] for t in rows)/1e6
        old = sum(base[key]['synth_us'] for key in items if key.startswith(name) or name=='all')/1e6
        first = statistics.mean(t['first_us'] for t in rows)/1e3
        print(name,len(rows),'audio %.3f synth %.4f ratio %.5f first_ms(avg) %.3f speedup %.3fx'%(duration,synth,synth/duration,first,old/synth))
print(len(base),'matching inputs, sample counts and PCM CRC32 values.')
print('Times use QEMU icount. They do not represent physical ESP32-C3 timings.')
