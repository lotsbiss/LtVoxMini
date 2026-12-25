"""Generate a separate single-core FAST profiling project or read its serial log.

The generated files live under build/profile or build/quality. Run the firmware only
on an ESP32-S3 with a compatible application partition. See PROFILE.md.
"""
import argparse
import csv
import json
import shutil
from pathlib import Path

board = Path(__file__).resolve().parent
root = board.parents[1]
component = Path("components/ltvox_mini")


def rd(file):
    return file.read_text(encoding="utf-8-sig")


def wr(file, data):
    file.write_text(data, encoding="utf-8")


def rep(source, marker, replacement):
    if marker not in source:
        raise ValueError(f"Profiling marker missing: {marker!r}")
    return source.replace(marker, replacement)



names='frontend dw_quant5 dw_dot_scale norm film gelu residual quant_fc fc_dot fc_scale token_adapter frame_adapter band_adapter noise_and_pack harmonics midpoint ifft reserved pcm_and_ola callback'.split()
head='''#include <stdint.h>
extern uint32_t op_cyc[], op_n[];
static inline uint32_t ccop(void){
    uint32_t now;
    __asm__ volatile ("rsr.ccount %0":"=a"(now)::"memory");
    return now;
}
#define BEGIN_OP(k) uint32_t opbeg_##k=ccop()
#define END_OP(k) do{uint32_t delta_=ccop()-opbeg_##k;op_cyc[k]+=delta_;op_n[k]++;}while(0)
'''


def instrument(source, pr):
    pr.mkdir(exist_ok=True,parents=True)
    s=rd(source/'tts.c')
    s=rep(s,'        while((rc=s64_encode_scoped','        BEGIN_OP(0);\n        while((rc=s64_encode_scoped')
    s=rep(s,'        rc=s64_synth(t,speed_q16,emit,user);','        END_OP(0);\n        rc=s64_synth(t,speed_q16,emit,user);')
    wr(pr/'tts.c',head+s)
    s=rd(source/'neural.c')
    def stamp(index,start,finish):
        nonlocal s
        i=s.index(start)
        j=s.index(finish,i+len(start))
        s=s[:i]+f'BEGIN_OP({index});\n    '+s[i:j]+f'END_OP({index});\n    '+s[j:]
    stamp(8,'const int8_t *u=m.q+w;', '// Bias scales')
    stamp(9,'// Bias scales','\n}\n#else')
    s=rep(s,'        return;\n    }\n#endif\n    unsigned si=sw+rows;',
         '        END_OP(9);return;\n    }\n#endif\n    unsigned si=sw+rows;')
    stamp(7,'uint32_t s=quant(x,q,cols);', 'product(m,q,s,w,sw')
    # The phone stack measures its own input quantization. Time-block FIR
    # and normalization use floating-point math and are marked separately.
    key = '    const int32_t *tap[LT_WINDOW];'
    s=rep(s, key, '    BEGIN_OP(2); unsigned op_quant_acc=0;\n'+key)
    key = '            uint32_t range = quant(window, bytes, LT_WINDOW);'
    s=rep(s, key, '            BEGIN_OP(1);\n'+key+'\n            op_quant_acc += ccop()-opbeg_1;')
    key = '    normalize(m, w, sw, state, channels);'
    s=rep(s, key, '''    END_OP(2);
    op_cyc[2]-=op_quant_acc;op_cyc[1]+=op_quant_acc;op_n[1]+=channels;
    BEGIN_OP(3); normalize(m, w, sw, state, channels); END_OP(3);''')
    stamp(4,'const int16_t (*film)[3] = m.v', 'unsigned matrix = w + 8*channels;')
    stamp(5,'for (unsigned c = 0; c < channels; ++c) {\n        int32_t x = hidden[c];', 'unsigned area = channels*')
    stamp(6,'const int8_t *skip = coeff', '\n}\n\n/* Write directly')
    for index,text in enumerate(('if (voice) adapt_token(voice, phone, &duration);',
                                 'adapt_coarse(m.v, row, delta, coarse);',
                                 'if (m.v) adapt_source(m.v, row, branch);'),10):
        s=rep(s,text,f'BEGIN_OP({index}); {text} END_OP({index});')
    s=rep(s,'#include "fast_time.inc"','\n'+rd(source/'fast_time.inc'))
    stamp(2,'unsigned slots=width==48?3:5;','float recip=width==48')
    stamp(3,'float recip=width==48','linear(m,z,w+8*width')
    stamp(5,'for(int i=0;i<width;i++)tmp[i]=fast_gelu(', 'linear(m,tmp,w+(9+width)')
    stamp(6,'for(int g=0;g<groups;g++){\n        float gain=', '\n}\n')
    wr(pr/'neural.c',head+s)
    s=rd(source/'vocoder.c')
    # The FAST renderer packs both spectra and computes the L1 bound in one pass.
    stamp(14,'int32_t *hr=d->hop.noise,*hi=hr+81;', 'uint32_t bound=pack_noise(')
    stamp(13,'uint32_t bound=pack_noise(', 'fft(r,im,bound);')
    stamp(16,'fft(r,im,bound);','int rc=synth_tick(d,step,emit,arg);')

    key = 'lt_mid_apply(d->midpoint,d->prior,h,t->speaker_index);'
    s=rep(s,key,'BEGIN_OP(15); '+key+' END_OP(15);')
    stamp(18,'int rc=synth_tick(d,step,emit,arg);','if(!rc)d->frame++;')
    s=rep(s,'#include "fast_mix.inc"',rd(source/'fast_mix.inc'))
    s=rep(s,'        if(emit(arg,d->hop.pcm,S64_HOP))return S64_ESTOP;', '''        BEGIN_OP(19);
        if(emit(arg,d->hop.pcm,S64_HOP))return S64_ESTOP;
        END_OP(19);''')
    wr(pr/'vocoder.c',head+s)
    s=rd(board/'main/main.c')
    s=rep(s,'    unsigned stack;','    unsigned stack, prior, gap, second;')
    s=rep(s,'    if (!s->samples) {','''    unsigned now=ccop();
    if(s->samples){
        unsigned dt=now-s->prior;
        if(dt>s->gap)s->gap=dt;
        if(s->samples==256)s->second=dt;
    }
    s->prior=now;
    if (!s->samples) {''')
    s=rep(s,'    sink_t s = {0};','''    for(int k=0;k<20;k++)op_cyc[k]=op_n[k]=0;
    sink_t s = {0};''')
    s=rep(s,'    fflush(stdout);','''    op_cyc[18]-=op_cyc[19];
    if(!warm){
        printf("GAP %d %u %u %u\\n",ram,i,s.second,s.gap);
        printf("OPS %d %u",ram,i);
        for(int k=0;k<20;k++)printf(" %u/%u",(unsigned)op_cyc[k],(unsigned)op_n[k]);
        puts("");
    }
    fflush(stdout);''')
    s=rep(s,'{2, 1, 3}','{2}')
    wr(pr/'main.c',head+'uint32_t op_cyc[20],op_n[20];\n'+s)


def prepare(quality=False):
    target = root / ("build/quality" if quality else "build/profile")
    project = target / "tests/board"
    core = target / component / "src/core"
    work = target / "instrumented"
    shutil.copytree(root / component, target / component, dirs_exist_ok=True)
    project.mkdir(parents=True, exist_ok=True)
    for file in ("sdkconfig.defaults", "CMakeLists.txt", "partitions.csv", "fast.json"):
        shutil.copyfile(board / file, project / file)
    shutil.copytree(board / "main", project / "main", dirs_exist_ok=True)
    if quality:
        with (board / "quality-independent.csv").open(encoding="utf-8-sig") as fp:
            rows = [r for r in csv.DictReader(fp) if r["suite"] == "CN6"]
        if len(rows) != 280:
            raise ValueError("Expected the locked 280-sentence CN6 corpus")
        text = ",\n".join(json.dumps(r["text"], ensure_ascii=False) for r in rows)
        main = project / "main/main.c"
        data = rep(rd(main), "{2, 1, 3}", "{2}")
        wr(main, rep(data, '#include "corpus.h"',
                     'static const char *const corpus[]={\n' + text + '\n};'))
        print(project)
        return
    instrument(root / component / "src/core", work)
    for file in ("tts.c", "neural.c", "vocoder.c"):
        shutil.copyfile(work / file, core / file)
    shutil.copyfile(work / "main.c", project / "main/main.c")
    print(project)


def summarize(log, output):
    expected = json.loads(rd(board / "fast.json"))
    cases, costs = {}, {}
    lines = rd(log).splitlines()
    if "BOARD PASS" not in lines:
        raise ValueError("Missing BOARD PASS")
    for line in lines:
        if line.startswith("OPS "):
            _, ram, index, *pairs = line.split()
            key = (int(ram), int(index))
            if key in costs or len(pairs) != len(names):
                raise ValueError(line)
            values = [tuple(map(int, pair.split("/"))) for pair in pairs]
            if any(len(v)!=2 or min(v)<0 for v in values):
                raise ValueError(line)
            costs[key] = values
        elif line.startswith("CASE "):
            row = dict(field.split("=") for field in line.split()[1:])
            key = (int(row["ram"]), int(row["id"]))
            if key in cases or row["voice"] != "02":
                raise ValueError(line)
            if [int(row["samples"]), row["crc"]] != expected[f"02-{key[1]}"]:
                raise ValueError(f"FAST reference mismatch: {line}")
            cases[key] = row
    if set(cases) != {(ram, i) for ram in (0,1) for i in range(8)} or cases.keys() != costs.keys():
        raise ValueError("Expected eight cases per memory mode")
    midpoint = names.index("midpoint")
    for ram in (0, 1):
        if not any(costs[ram, i][midpoint][1] for i in range(8)):
            raise ValueError(f"Missing midpoint calls for ram={ram}. Enable midpoint profiling.")
    output.parent.mkdir(parents=True, exist_ok=True)
    with output.open("w", encoding="utf-8", newline="") as stream:
        writer = csv.writer(stream)
        writer.writerow("ram operator calls cycles output_frames cycles_per_frame percent".split())
        for mode, label in enumerate(("SRAM", "PSRAM")):
            keys = [(mode, i) for i in range(8)]
            total = 240 * sum(int(cases[k]["us"]) for k in keys)
            frames = sum(int(cases[k]["samples"]) for k in keys) // 256
            rest = total
            for j, op in enumerate(names + ["other"]):
                cycles, count = rest, 0
                if op != "other":
                    cycles = sum(costs[k][j][0] for k in keys)
                    count = sum(costs[k][j][1] for k in keys)
                    rest -= cycles
                writer.writerow([label, op, count, cycles, frames,
                                 round(cycles / frames, 2), round(100 * cycles / total, 3)])
    print(output)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--log", type=Path, help="summarize an existing profiler log")
    parser.add_argument("--output", type=Path, default=root / "build/fast-cycles.csv",
                        help="write operator totals (default: build/fast-cycles.csv)")
    parser.add_argument("--quality", action="store_true", help="build the uninstrumented 280-case project")
    args = parser.parse_args()
    if args.log:
        summarize(args.log, args.output)
    else:
        prepare(args.quality)
