"""Run the same test input with the host scalar C renderer. No audio files are written."""
from pathlib import Path
import argparse
import csv
import ctypes as ct
import json
import re
import zlib

root = Path(__file__).resolve().parents[1]
models = root / 'components/ltvox_mini/models'


class Reference:
    def __init__(self):
        self.dll = ct.CDLL(str(root / 'build_host/quick.dll'))
        self.model = (models/'voice.s64').read_bytes()
        speakers = models / 'fast'
        voices = self.voices = b''.join((speakers/f'0{i}.lva').read_bytes() for i in (1, 2, 3))
        assert not self.dll.openmini(self.model, len(self.model), voices, len(voices))
        self.pcm = (ct.c_int16 * (120*24000))()
        assert self.dll.synth('你好。'.encode(), 2, 65536, self.pcm, len(self.pcm), 1) == -7

    def render(self, name, text, speed=100):
        # Match the existing C3 split for the 193-character stress case.
        if name == 'S3-B11':
            assert text == '[02]' + '请'*193
            text = text[:148] + '[02]' + text[148:]
        voice = 1
        out = bytearray()
        for part in re.split(r'(\[0[123]\]|【0[123]】)', text):
            if not part.strip():
                continue
            if re.fullmatch(r'\[0[123]\]|【0[123]】', part):
                voice = int(part[2])
                continue
            n = self.dll.synth(part.lstrip(' \r\n\t').encode(), voice, (speed*65536+50)//100,
                               self.pcm, len(self.pcm), 0)
            assert n > 0 and n % 256 == 0, (name, n)
            out.extend(memoryview(self.pcm).cast('B')[:n*2])
        return out


def validate(builds, quality, model, english=False, tuning=False):
    ref = Reference()
    if model:
        import numpy as np
        import onnxruntime as ort
        from scipy.signal import resample_poly
        opt = ort.SessionOptions()
        opt.intra_op_num_threads = 4
        opt.inter_op_num_threads = 1
        opt.log_severity_level = 3
        net = ort.InferenceSession(str(model), opt, providers=['CPUExecutionProvider'])
        key = net.get_inputs()[0].name

    reports = []
    for folder in builds:
        p = root / folder / ('tuning.json' if tuning else 'english.json' if english else 'quality.json' if quality else 'results.json')
        reports.append(json.loads(p.read_text('utf8'))['cases'])
    if quality or english or tuning:
        tests = json.loads((root/'tests'/('tuning.json' if tuning else 'english.json' if english else 'quality.json')).read_text('utf8'))
    else:
        tests = {k: v['text'] for k, v in reports[0].items()}
    for data in reports:
        assert data.keys() == tests.keys()
    rows = []
    for name, text in tests.items():
        speed = int(name[5:]) if name.startswith('speed') else 100
        buf = ref.render(name, text, speed)
        n, crc = len(buf)//2, '%08x' % zlib.crc32(buf)
        for data in reports:
            row = data[name]
            assert (n, crc, text) == (row['samples'], row['crc32'], row['text']), (name, n, crc, row)
        if model:
            raw = np.frombuffer(buf, dtype=np.int16)
            clips = int(np.count_nonzero((raw == 32767) | (raw == -32768)))
            x = raw.astype(np.float32) / 32768
            peak, rms = float(abs(x).max()), float(np.sqrt(np.mean(x*x)))
            x *= min(.91/max(1e-8, peak), .082/max(1e-6, rms))
            score = float(net.run(None, {key: resample_poly(x, 2, 3)[None, :]})[0].item())
            rows.append((name, n, crc, clips, peak, rms, score))
            if len(rows) % 40 == 0:
                print(len(rows), 'mean', round(float(np.mean([r[-1] for r in rows])), 4), flush=True)
    if reports:
        print(len(tests), 'PCM lengths and CRC32 verified', *builds, flush=True)
    if model:
        with (root/'build_host/quick-scores.csv').open('w', newline='', encoding='utf8') as fp:
            writer = csv.writer(fp)
            writer.writerow(('id','samples','crc32','clips','peak','rms','UTMOS'))
            writer.writerows(rows)
        for prefix in ['CN6-', 'board-', 'board-01-', 'board-02-', 'board-03-']:
            group = [r for r in rows if r[0].startswith(prefix)]
            if not group:
                continue
            scores = np.array([r[-1] for r in group])
            print(prefix, len(group), round(scores.mean(), 4), 'below 3.8', int((scores<3.8).sum()),
                  'clips', sum(r[3] for r in group), 'peak', max(r[4] for r in group), flush=True)


if __name__ == '__main__':
    ap = argparse.ArgumentParser()
    ap.add_argument('builds', nargs='*')
    suite = ap.add_mutually_exclusive_group()
    suite.add_argument('--quality', action='store_true')
    suite.add_argument('--english', action='store_true')
    suite.add_argument('--tuning', action='store_true')
    ap.add_argument('--model', type=Path, help='Local UTMOS22 Strong ONNX, runs only with --quality')
    args = ap.parse_args()
    if not args.builds and not args.quality:
        ap.error('Supply at least one build directory')
    if args.model and not args.quality:
        ap.error('Use --quality with --model')
    validate(args.builds, args.quality, args.model, args.english, args.tuning)
