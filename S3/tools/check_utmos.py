"""Score 02 using a local UTMOS22 Strong ONNX file. Requires a VS x64 tools shell.

The portable FAST reference must match the bundled reference PCM CRC values and
sample count. The model itself is external to this project.
"""
import argparse
import csv
import ctypes as ct
import subprocess
import tempfile
import zlib
from pathlib import Path

import numpy as np
import onnxruntime as ort
from scipy.signal import resample_poly

root = Path(__file__).resolve().parents[1]
component = root / "components/ltvox_mini"
core = component / "src/core"

bridge = r'''#include "tts.h"
#include <string.h>
static S64Tts ctx;
static int16_t *out;
static int at;
static int sink(void *arg,const int16_t *v,unsigned len){
    if(at+len>24000*120)return 1;
    memcpy(out+at,v,2*len);at+=len;return 0;
}
__declspec(dllexport) int openmini(const void *model,unsigned size,const LtSpeaker *sp){
    int rc=s64_init(&ctx,model,size);ctx.speaker=sp;ctx.speaker_index=1;return rc;
}
__declspec(dllexport) int synth(const char *txt,int16_t *dst,unsigned speed){
    out=dst;at=0;int rc=s64_say_n(&ctx,txt,strlen(txt),speed,sink,NULL);
    return rc?rc:at;
}
'''

def build_reference(work):
    source = work / "bridge.c"
    source.write_text(bridge, encoding="utf-8")
    flags = ["/nologo", "/utf-8", "/O2", "/MT", "/D_CRT_SECURE_NO_WARNINGS",
             "/I" + str(core), "/DS64_WIDTH=24",
             "/DLT_CN51", "/DLT_CONTEXT_FOLLOWUP", "/DLTVOX_MINI_MIDPOINT=1"]
    subprocess.run(["cl", *flags, "/std:c++17", "/c", component / "src/normalize.cpp"],
                   cwd=work, check=True)
    files = [core / name for name in ("frontend.c", "s64_flash.c", "ltg2p.c",
                                      "tts.c", "neural.c", "vocoder.c")]
    subprocess.run(["cl", *flags, "/std:c11", "/LD", *files, source, "normalize.obj",
                    "/link", "/OUT:fast.dll"], cwd=work, check=True)
    return ct.CDLL(str(work / "fast.dll"))


def check(dll, model, output):
    weights = (component / "models/voice.s64").read_bytes()
    voice = (component / "models/fast/02.lva").read_bytes()
    if dll.openmini(weights, len(weights), voice):
        raise RuntimeError("Unable to initialize LtVoxMini")
    opts = ort.SessionOptions()
    opts.intra_op_num_threads = 4
    opts.inter_op_num_threads = 1
    opts.log_severity_level = 3
    net = ort.InferenceSession(str(model), opts, providers=["CPUExecutionProvider"])
    key = net.get_inputs()[0].name
    pcm = np.empty(120 * 24000, dtype=np.int16)
    rows = []
    with (root / "tests/board/quality-independent.csv").open(encoding="utf-8-sig") as fp:
        for row in csv.DictReader(fp):
            n = dll.synth(row["text"].encode(), ct.c_void_p(pcm.ctypes.data), 65536)
            if n != int(row["samples"]) or f"{zlib.crc32(pcm[:n]):08x}" != row["crc32"]:
                raise RuntimeError("PCM mismatch in " + row["id"])
            x = pcm[:n].astype(np.float32) / 32768
            x *= min(.91 / max(1e-8, float(abs(x).max())),
                     .082 / max(1e-6, float(np.sqrt(np.mean(x*x)))))
            mos = float(net.run(None, {key: resample_poly(x, 2, 3)[None, :]})[0].item())
            rows.append((row["suite"], row["id"], mos))
    output.parent.mkdir(parents=True, exist_ok=True)
    with output.open("w", encoding="utf-8", newline="") as fp:
        writer = csv.writer(fp)
        writer.writerow(("suite", "id", "utmos"))
        writer.writerows(rows)
    for suite in ("CN6", "board"):
        scores = [r[2] for r in rows if r[0] == suite]
        print(suite, len(scores), "mean", np.mean(scores), "below 3.8", sum(x < 3.8 for x in scores))


if __name__ == "__main__":
    import _ctypes
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("model", type=Path)
    parser.add_argument("--output", type=Path, default=root / "build/scores.csv",
                        help="write per-utterance scores (default: build/scores.csv)")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="mini_s3_") as tmp:
        dll = build_reference(Path(tmp))
        try:
            check(dll, args.model, args.output)
        finally:
            _ctypes.FreeLibrary(dll._handle)
