"""Build one self-contained offline audition page from the S3 component."""
from pathlib import Path
import argparse, base64, csv, json, os, shutil, subprocess, html

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
SRC = ROOT / 'components/ltvox_mini/src'
BOARD = ROOT / 'tests/board'
DEFAULT_WORK = ROOT / 'build/web'
PAGE = ROOT / 'dist/LtVoxMini-S3.html'

def compile_engine(sdk, dst):
    dst.mkdir(parents=True, exist_ok=True)
    env = dict(os.environ, TEMP=str(dst), TMP=str(dst), TMPDIR=str(dst))
    def tool(name):
        exe = shutil.which(name, path=str(sdk) if sdk else None)
        if not exe:
            raise SystemExit('Missing ' + name + ', pass --sdk with the LLVM bin directory.')
        return exe
    core = SRC / 'core'
    opts = ['-target', 'wasm32-freestanding', '-ffreestanding', '-O3', '-mbulk-memory',
            '-ffp-contract=off', '-fwrapv', '-fno-strict-aliasing', '-fno-stack-protector',
            '-nostdlib', '-flto', '-I'+str(HERE), '-I'+str(core), '-DS64_WIDTH=24',
            '-DLT_CN51', '-DLT_CONTEXT_FOLLOWUP', '-DLTVOX_MINI_WEB']
    if os.environ.get("LTVOX_MINI_RESIDUAL03", "1") != "0":
        opts.append("-DLTVOX_MINI_RESIDUAL03=1")
    if os.environ.get('LTVOX_MINI_MIDPOINT', '1') != '0':
        opts.append('-DLTVOX_MINI_MIDPOINT=1')
    sources = [core/(fn+'.c') for fn in ('tts','frontend','s64_flash','ltg2p','neural','vocoder')]
    objects = []
    for src in sources + [SRC/'normalize.cpp', HERE/'bridge.c']:
        flags = ['-std=c++17','-fno-rtti','-fno-exceptions','-fno-threadsafe-statics'] if src.suffix=='.cpp' else ['-std=c11']
        obj = dst / (src.stem+'.o')
        subprocess.run([tool('clang'), *opts, *flags, '-c', src, '-o', obj], check=True, env=env)
        objects.append(obj)
    wasm = dst/'mini.wasm'
    subprocess.run([tool('wasm-ld'), '--no-entry', '--export-memory', '--strip-all',
                    '-z','stack-size=131072', *objects, '-o', wasm], check=True, env=env)
    print(wasm, wasm.stat().st_size, 'bytes')

def pack(dst):
    def b64(p):
        return base64.b64encode(p.read_bytes()).decode('ascii')
    models = SRC.parent / 'models'
    with (BOARD/'quality-independent.csv').open(encoding='utf-8-sig', newline='') as f:
        rows = list(csv.DictReader(f))
    data = {
        'wasm': b64(dst/'mini.wasm'),
        'model': b64(models/'voice.s64'),
        'voices': [b64(models/'fast'/(v+'.lva')) for v in ('01','02','03')],
        'cases': [r['text'] for r in rows if r['suite']=='board'],
        'quality': [[r['id'],r['text']] for r in rows if r['suite']=='CN6'],
        'refs': json.loads((BOARD/'fast.json').read_text(encoding='utf-8-sig')),
    }
    if len(data['cases']) != 8 or len(data['quality']) != 280 or len(data['refs']) != 24:
        raise ValueError('Incomplete S3 reference data')
    data_json = json.dumps(data, ensure_ascii=False, separators=(',',':')).replace('<', r'\u003c')
    page = (HERE/'page.html').read_text(encoding='utf-8')
    for key,file in [('STYLE','style.css'),('ENGINE','engine.js'),('UI','ui.js')]:
        page = page.replace('@@'+key+'@@',(HERE/file).read_text(encoding='utf-8'))
    page = page.replace('@@DATA@@',data_json)
    # Use the same required notice set as the standalone component.
    from runpy import run_path
    files = run_path(str(ROOT / "tools/package.py"))["notice_files"](SRC.parent)
    attribution = "\n\n".join(p.name + "\n\n" + p.read_text(encoding="utf-8-sig") for p in files)
    page = page.replace("@@NOTICES@@",html.escape(attribution, quote=False))
    assert '@@' not in page
    PAGE.parent.mkdir(exist_ok=True)
    PAGE.write_text(page, encoding='utf-8')
    print(PAGE, PAGE.stat().st_size, 'bytes')

if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--sdk', type=Path)
    parser.add_argument('--work-dir', type=Path, default=DEFAULT_WORK,
                        help='Directory for temporary objects and mini.wasm')
    parser.add_argument('--step', choices=['wasm','html','all'], default='all')
    args = parser.parse_args()
    dst = args.work_dir.resolve()
    sdk = args.sdk
    if not sdk and os.name == 'nt':
        sdk = next(Path('C:/Program Files/dotnet/packs').glob('Microsoft.NET.Runtime.Emscripten.*.Sdk.win-x64/*/tools/bin'),None)
    if args.step != 'html':
        compile_engine(sdk, dst)
    if args.step != 'wasm':
        pack(dst)
