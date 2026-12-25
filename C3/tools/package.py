"""Package the IDF project and component. Add --firmware after building the default application."""
from argparse import ArgumentParser
from pathlib import Path
import json
from zipfile import ZipFile, ZIP_DEFLATED
from struct import unpack_from, pack
from zlib import crc32

root = Path(__file__).resolve().parents[1]
component = root/'components/ltvox_mini'
ap = ArgumentParser()
ap.add_argument('--output-dir', type=Path, default=root/'Releases',
                help='Destination for ZIP files (default: C3/Releases)')
ap.add_argument('--firmware', action='store_true')
ap.add_argument('--build-dir', type=Path, default=root/'build',
                help='ESP-IDF build directory for --firmware')
ap.add_argument('--component-only',action='store_true',help='Prepare the component ZIP for a separate consumer build')
args = ap.parse_args()
if args.component_only and args.firmware:
    ap.error('Choose either --component-only or --firmware')
output_dir = args.output_dir.resolve()
output_dir.mkdir(parents=True, exist_ok=True)


def voice_package():
    blob=(component/'models/voice.s64').read_bytes()
    tag, model, han, words, lists, bitmap, reserved, check=unpack_from('<4s6HI',blob)
    if (tag!=b'S66F' or reserved or bitmap!=94 or blob[20:24]!=b'BI26' or
            len(blob)!=20+4*model+han+words+lists+bitmap or crc32(blob[20:])!=check):
        raise ValueError('Expected the current five-section S66F voice')
    return blob


def component_files():
    yield from ('CMakeLists.txt', 'README.md', 'include/ltvox_mini.h',
                'src/assets.S', 'src/c3_kernels.S', 'src/ltvox_mini.c',
                'models/voice.s64',
                'models/fast/01.lva', 'models/fast/02.lva', 'models/fast/03.lva')
    required = {'Apache-2.0.txt','CMUdict-LICENSE.txt','LtVox-NOTICE.txt',
                'NOTICE.txt','ORIGIN.md','PYPINYIN.txt'}
    licenses = component/'licenses'
    if {p.name for p in licenses.iterdir()} != required:
        raise ValueError('Check current C3 license and notice inventory.')
    for name in sorted(required):
        file = licenses/name
        if not file.is_file() or not file.stat().st_size:
            raise ValueError('Missing license or notice: '+name)
        yield 'licenses/'+name
    for file in sorted((component/'src/core').iterdir()):
        if file.is_file() and file.suffix in {'.h','.c','.cpp','.inc'}:
            yield file.relative_to(component).as_posix()


def package(name, folder, prefix, files):
    target = output_dir/(name+'.zip')
    with ZipFile(target, 'w', ZIP_DEFLATED, compresslevel=9) as out:
        for rel in files:
            out.write(folder/rel, prefix+'/'+rel)
    print(target)


project = [
    'CMakeLists.txt','README.md','LICENSE','NOTICE','.gitignore','.gitattributes','sdkconfig.defaults','partitions.csv',
    'main/CMakeLists.txt','main/audio.c','main/audio.h','main/main.c',
    'examples/dialogue.txt','examples/three-voices.txt','examples/weather.txt',
    'tools/host.py','tools/host.cmd','tools/check.py','tools/compare.py','tools/package.py',
    'tools/technical_en.py','tools/technical_en.tsv','tools/common_en.py','tools/common_en.tsv','tools/required_en.tsv','tools/device_en.tsv',
    'tests/dma_check.py','tests/host.c','tests/s3.json','tests/quality.json','tests/RESULTS.md',
    'tests/english.py','tests/english.json','tests/tuning.json',
    'tests/firmware.csv','tests/voice03.csv','tests/voice03.py','tests/consumer/CMakeLists.txt','tests/consumer/sdkconfig.defaults',
    'tests/consumer/main/CMakeLists.txt','tests/consumer/main/consumer.c','tools/FIRMWARE.md'
]
project.extend('tools/g2p/'+name for name in (
    'README.md', 'align.cpp', 'corpus.h', 'train.cpp', 'build.cmd',
    'generate.py', 'bench.py', 'check.c', 'split.py'))
voice=voice_package()
component_names=list(component_files())
project.extend('components/ltvox_mini/'+f for f in component_names)
package('ltvox-mini-esp32c3-component',component,'ltvox_mini',component_names)
if not args.component_only:
    package('LtVoxMini-C3',root,'LtVoxMini-C3',project)

if args.firmware:
    build=args.build_dir.resolve()
    app=json.loads((build/'project_description.json').read_text('utf8'))
    if app['project_name']!='LtVoxMini' or app['target']!='esp32c3':
        raise ValueError('Expected an ESP32-C3 build of LtVoxMini')
    config=(build/'CMakeCache.txt').read_text('utf8')
    for opt,val in (('FAST','ON'),('HOT','ON'),('DIRECT_PHASE','OFF')):
        if 'LT_MINI_'+opt+':BOOL='+val not in config.splitlines():
            raise ValueError('Use the default build for the PDM package')
    if 'LTVOX_MINI_RESIDUAL03:BOOL=ON' not in config.splitlines():
        raise ValueError('Rebuild the PDM image with LTVOX_MINI_RESIDUAL03 enabled')
    prefix='LtVoxMini-C3-PDM/'
    target=output_dir/'LtVoxMini-C3-PDM.zip'
    files=(build/'flash_args').read_text('utf8').splitlines()[1:]
    expected={0x0:'bootloader/bootloader.bin',0x8000:'partition_table/partition-table.bin',
              0x10000:'LtVoxMini.bin'}
    if {int(off,0):path.replace('\\','/') for off,path in (r.split() for r in files if r)}!=expected:
        raise ValueError('Unexpected flash layout')
    app_bytes=(build/'LtVoxMini.bin').read_bytes()
    speakers=[(component/f'models/fast/0{i}.lva').read_bytes() for i in (1,2,3)]
    # The learned extension is stored separately from the three frozen adapters.
    source=(component/'src/core/lr_data.inc').read_text('utf8')
    for name,fmt in (('lr_nodes','B'),('lr_leaves','h'),('lr_slope','h')):
        start=source.index('{',source.index(name+'['))
        raw=source[start:source.index('};',start)+1]
        rows=json.loads(raw.replace('{','[').replace('}',']'))
        def flatten(a):
            if isinstance(a,list):
                for q in a:
                    yield from flatten(q)
            else:
                yield a
        values=list(flatten(rows))
        if pack('<'+fmt*len(values),*values) not in app_bytes:
            raise ValueError('Missing or stale 03 residual table: '+name)
    for index, speaker in enumerate(speakers, 1):
        if len(speaker)!=12080:
            raise ValueError(f'Expected 12,080 bytes in voice 0{index}')
        # The opening coefficients identify each speaker even if later
        # processing layers differ. Reject duplicate or stale variants.
        if app_bytes.count(speaker[:64])!=1 or app_bytes.count(speaker)!=1:
            raise ValueError(f'Expected exactly one copy of voice 0{index} in the firmware')
    if app_bytes.count(voice)!=1 or app_bytes.count(b''.join(speakers))!=1:
        raise ValueError('Firmware does not contain the current model and speakers. Rebuild it first.')
    with ZipFile(target,'w',ZIP_DEFLATED,compresslevel=9) as out:
        for f in [*expected.values(),'flash_args']:
            out.write(build/f,prefix+f)
        out.write(root/'tools/FIRMWARE.md',prefix+'README.md')
        out.write(root/'LICENSE',prefix+'LICENSE')
        out.write(root/'NOTICE',prefix+'NOTICE')
        for rel in component_names:
            if rel.startswith('licenses/'):
                out.write(component/rel,prefix+'components/ltvox_mini/'+rel)
    print(target)
