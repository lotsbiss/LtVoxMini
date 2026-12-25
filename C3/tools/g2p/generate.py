"""Train a CMUdict-only model, optionally verify packed C vs. plain trees."""
import argparse
import os
from pathlib import Path
import shutil
import subprocess
from bench import score

HERE = Path(__file__).resolve().parent


def run(*cmd):
    subprocess.run([str(x) for x in cmd], check=True)


def build(name, *sources, cpp=False):
    if os.name == "nt":
        flags = ["/EHsc", "/std:c++17", "/wd4505"] if cpp else ["/std:c11"]
        run("build.cmd", *flags, *sources, "/Fe:"+name+".exe")
    else:
        flags = ["c++", "-std=c++17"] if cpp else ["cc", "-std=c99"]
        run(*flags, "-O2", "-o", name+".exe", *sources)
    return Path(name+".exe").resolve()


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--runtime", required=True, type=Path, help="directory with ltg2p.c and both headers")
    p.add_argument("--train", required=True, type=Path)
    p.add_argument("--dev", type=Path, help="verify and score on this TSV")
    p.add_argument("--out", required=True, type=Path, help="new scratch directory")
    p.add_argument("--kib", default=[12], nargs="+", type=int, choices=range(4, 33))
    p.add_argument("--compare", type=Path, help="optional shipped .inc for the first selected budget")
    a = p.parse_args()
    train = a.train.resolve(strict=True)
    dev = a.dev.resolve(strict=True) if a.dev else None
    compare = a.compare.resolve(strict=True) if a.compare else None
    runtime = a.runtime.resolve(strict=True)
    a.out.mkdir(parents=True, exist_ok=False)
    os.chdir(a.out)
    for name in ("corpus.h", "align.cpp", "train.cpp", "check.c", "build.cmd"):
        shutil.copyfile(HERE / name, name)
    for name in ("ltg2p.c", "ltg2p.h", "ltg2p_features.h"):
        shutil.copyfile(runtime / name, name)
    align = build("align", "align.cpp", cpp=True)
    trainer = build("train", "train.cpp", cpp=True)
    with open("alignment_stats.txt", "w", encoding="ascii") as log:
        subprocess.run([str(align), str(train), "aligned.tsv"], check=True, stdout=log)
    models = {k: Path(f"model{k}.inc") for k in a.kib}
    run(trainer, "aligned.tsv", dev or "-",
        *(v for k, model in models.items() for v in (k*1024, model)))
    first = next(iter(models.values()))
    if compare:
        if first.read_text(encoding="ascii") != compare.read_text(encoding="ascii"):
            raise ValueError("generated C initializer differs from shipped model")
        print("Generated C initializer matches shipped model (line endings ignored).", flush=True)
    if dev:
        for k, model in models.items():
            Path("model.c").write_text(f'#define LTG2P_MODEL "{model}"\n#include "ltg2p.c"\n', encoding="ascii")
            exe = build(f"check{k}", "model.c", "check.c")
            score(exe, dev, model)
    shutil.copyfile(first, "ltg2p_data.inc")
    print(f"Selected model: {Path('ltg2p_data.inc').resolve()}")


if __name__ == "__main__":
    main()
