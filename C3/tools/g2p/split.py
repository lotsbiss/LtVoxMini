"""Prepare a fixed CMUdict split before any model selection. Requires cmudict==1.1.3."""
import argparse, cmudict, pathlib, hashlib, json, re
OUT=None
SEED="LtVoxMini-CMU-v1-20261225"
assert cmudict.__version__=="1.1.3"
words={}
for w,p in cmudict.entries():
    w=w.lower()
    if re.fullmatch("[a-z]+(?:'[a-z]+)?", w):
        p=' '.join(p)
        if p not in words.setdefault(w,[]): words[w].append(p)
def family(w):
    if w.endswith("'s") and w[:-2] in words: return family(w[:-2])
    for suffix,tail in [('ies','y'),('ied','y'),('ing','e'),('ing',''),('ed','e'),('ed',''),('es',''),('s','')]:
        if w.endswith(suffix):
            b=w[:-len(suffix)]+tail
            if len(b)>=3 and b in words: return family(b)
            if suffix in ('ing','ed') and not tail and len(b)>=4 and b[-1]==b[-2] and b[:-1] in words: return family(b[:-1])
    return w
def subset(w):
    k=int.from_bytes(hashlib.sha256((SEED+':'+family(w)).encode('ascii')).digest()[:8], 'big') % 100
    return 'train' if k<90 else 'dev' if k<95 else 'test'
def prepare():
    folds={s:[] for s in ['train','dev','test']}
    stats={}
    for w in sorted(words): folds[subset(w)].append(w)
    for s,v in folds.items():
        lines=[w+'\t'+p+'\n' for w in v for p in words[w]]
        f=OUT/(s+'.tsv' if s!='test' else 'holdout/test.tsv')
        f.parent.mkdir(exist_ok=True)
        f.write_bytes(''.join(lines).encode('ascii'))
        stats[s]=dict(words=len(v), pronunciations=len(lines), families=len(set(map(family,v))), max_letters=max(map(len,v)))
    assert sum(row['families'] for row in stats.values())==len(set(map(family,words)))
    print(stats)
    (OUT/'split.json').write_text(json.dumps(dict(seed=SEED,cmudict=cmudict.__version__,counts=stats),indent=2),'ascii')
if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out",type=pathlib.Path,required=True,help="new scratch directory")
    OUT=parser.parse_args().out
    OUT.mkdir(parents=True,exist_ok=False)
    prepare()
