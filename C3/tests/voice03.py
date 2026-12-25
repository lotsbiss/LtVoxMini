"""Cross-check the host renderer including in-line voice changes."""
from pathlib import Path
import argparse
import csv
import sys
import zlib

root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root / "tools"))
from host import Reference

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--off", action="store_true", help="Use with tools/host.cmd built in OFF mode")
    args = ap.parse_args()
    with (root / "tests" / "voice03.csv").open(encoding="utf-8-sig") as f:
        cases = list(csv.DictReader(f))
    ref = Reference()
    column = "quick_off" if args.off else "quick"
    for row in cases:
        x = ref.render(row["id"], row["text"], int(row["speed"]))
        actual = (len(x)//2, "%08x" % zlib.crc32(x))
        expected = (int(row["samples"]), row[column])
        if actual != expected:
            raise SystemExit(f"{column} {row['id']}: {actual} != {expected}")
    print("PASS", column, len(cases))

if __name__ == "__main__":
    main()
