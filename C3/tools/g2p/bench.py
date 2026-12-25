"""Compare actual C byte output to an uncompressed-tree trace and CMUdict."""
from pathlib import Path
import subprocess

NAMES = "AA AE AH AO AW AY B CH D DH EH ER EY F G HH IH IY JH K L M N NG OW OY P R S SH T TH UH UW V W Y Z ZH".split()
VOWELS = {i for i, p in enumerate(NAMES) if p[0] in "AEIOU"}


def phone(s):
    if s[-1].isdigit():
        return NAMES.index(s[:-1]) + 64 * int(s[-1])
    return NAMES.index(s)


def distance(a, b):
    if a == b:
        return 0
    d = list(range(len(b)+1))
    for i, x in enumerate(a, start=1):
        last, d[0] = d[0], i
        for j, y in enumerate(b, start=1):
            last, d[j] = d[j], min(d[j]+1, d[j-1]+1, last+(x != y))
    return d[-1]


def score(exe, dev, model):
    refs = {}
    for line in dev.read_text(encoding="ascii").splitlines():
        w, *p = line.split()
        refs.setdefault(w, []).append([phone(x) for x in p])
    out = subprocess.run([str(exe.resolve())], check=True, text=True,
                         input="\n".join(refs)+"\n", stdout=subprocess.PIPE).stdout
    actual = out.splitlines()
    expected = Path(str(model)+".ref").read_text(encoding="ascii").splitlines()
    if len(actual) != len(refs) or len(expected) != len(refs):
        raise ValueError("missing or duplicated output")
    err, den, exact = [0, 0], [0, 0], [0, 0]
    for a, e in zip(actual, expected):
        if a != e:
            raise ValueError(f"C vs. uncompressed tree: {a!r} != {e!r}")
        w, *values = a.split()
        pred = list(map(int, values))
        for p in pred:
            if not (0 <= p < 192 and p & 63 < 39 and (p < 64 or p & 63 in VOWELS)):
                raise ValueError((w, p))
        for j, mask in enumerate((255, 63)):
            p = [v & mask for v in pred]
            ds = [distance(p, [v & mask for v in r]) for r in refs[w]]
            d = min(ds)
            err[j] += d
            den[j] += len(refs[w][ds.index(d)])
            exact[j] += d == 0
    size = model.read_text(encoding="ascii").split("ltg2p_data[] = {")[1].count(",")
    print(f"{size} bytes | C/tree matches {len(actual)} | "
          f"WAcc {100*exact[0]/len(actual):.2f}% / {100*exact[1]/len(actual):.2f}% | "
          f"PER {100*err[0]/den[0]:.2f}% / {100*err[1]/den[1]:.2f}%", flush=True)
