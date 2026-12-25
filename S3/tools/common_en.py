"""Pack editable CMU-style lexicons into the on-device phone vocabulary."""
import argparse
import ctypes
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
CORE = HERE.parent / "components" / "ltvox_mini" / "src" / "core"
# The speech model orders onsets/codas before vowel nuclei. An English
# embedding is selected by the base symbol and one of six local slots.
BASE = "B CH D DH F G HH JH K L M N NG P R S SH T TH V W Y Z ZH AA AE AH AO AW AY EH ER EY IH IY OW OY UH UW AX XR".split()
CMU = sorted(BASE[:-2])


def slots(phones):
    ids = []
    for token in phones:
        token = {"AH0": "AX0", "ER0": "XR0"}.get(token, token)
        base = token.rstrip("012")
        symbol = BASE.index(base)
        if symbol < 24:
            if token != base:
                raise ValueError(token)
            ids.append((symbol, 0))
        else:
            if len(token) != len(base) + 1:
                raise ValueError(token)
            ids.append((symbol, "120".index(token[-1]) + 1))
    centers = [i for i, (_, stress) in enumerate(ids) if stress]
    result = []
    for i, (symbol, stress) in enumerate(ids):
        if not stress:
            # Equidistant consonants belong to the following vowel.
            near = min(centers, key=lambda j: (abs(i - j), -j), default=len(ids))
            stress = 4 if near > i else 5
        result.append(4 + 6 * symbol + stress)  # on flash, relative to 500
    return result


def read_words(file):
    rows = {}
    for i, line in enumerate(Path(file).read_text(encoding="utf-8-sig").splitlines(), 1):
        fields = line.split("#", 1)[0].split()
        if not fields:
            continue
        key, *phones = fields
        if key in rows or not re.fullmatch("[a-z]+(?:'[a-z]+)*", key) or not phones:
            raise ValueError(f"{file}:{i}: duplicate or malformed word {key}")
        # Keep a separately pronounced component's final consonants as codas.
        # Other compounds already split at the same point by nearest vowel.
        split = {"ltvoxmini": 8, "ltvoxpro": 8, "riscv": 4, "icloud": 1}.get(key)
        rows[key] = slots(phones[:split]) + (slots(phones[split:]) if split else [])
    return rows


def array(name, values, size=8):
    if max(values, default=0) >= (1 << size):
        raise ValueError(f"{name}: table too large")
    lines = [f"static const uint{size}_t {name}[] = {{"]
    for i in range(0, len(values), 24):
        lines.append("    " + ",".join(map(str, values[i:i+24])) + ",")
    return "\n".join(lines + ["};", ""])


def pack(rows, prefix):
    # One or two implicit initial characters, followed by length, tail, phones.
    # A single length octet covers all records up to 15 letters / 15 phones.
    common = prefix == "lex"
    entries = [[] for _ in range(26 * (27 if common else 1))]
    for key, ids in sorted(rows.items()):
        bucket = ord(key[0]) - ord("a")
        if common:
            if len(key) < 2:
                raise ValueError("Put isolated letters in technical_en.tsv")
            second = 26 if key[1] == "'" else ord(key[1]) - ord("a")
            bucket = 27 * bucket + second
        suffix = key[2 if common else 1:].encode("ascii")
        if len(suffix) > 15 or len(ids) > 15:
            raise ValueError(f"{key}: suffix and pronunciation must each fit 15 bytes")
        entries[bucket].extend([len(ids) * 16 + len(suffix), *suffix, *ids])
    offsets = [0]
    data = []
    for group in entries:
        data.extend(group)
        offsets.append(len(data))
    # The diagnostic --full variant may exceed the default 16-bit offsets.
    bits = 16 if len(data) < 65536 else 32
    body = array("en_" + prefix + "_at", offsets, bits) + array("en_" + prefix, data)
    return body, (bits // 8) * len(offsets) + len(data)


def compile_predictor(directory):
    """Build only LtG2P. The renderer, voice and previous lexicons are not used."""
    src = CORE / "ltg2p.c"
    env = os.environ.copy()
    if sys.platform == "win32":
        cl = shutil.which("cl")
        if not cl:
            setup = env.get("VCVARS64")
            if not setup:
                vswhere = Path(os.environ["ProgramFiles(x86)"]) / "Microsoft Visual Studio/Installer/vswhere.exe"
                install = subprocess.check_output([vswhere, "-latest", "-products", "*", "-requires",
                    "Microsoft.VisualStudio.Component.VC.Tools.x86.x64", "-property", "installationPath"],
                    text=True).strip()
                setup = Path(install) / "VC/Auxiliary/Build/vcvars64.bat"
            lines = subprocess.check_output(f'cmd /d /c call "{setup}" >nul && set',
                                            encoding="mbcs", errors="replace").splitlines()
            for line in lines:
                if "=" in line and not line.startswith("="):
                    k, v = line.split("=", 1)
                    env[k.upper()] = v
            cl = shutil.which("cl.exe", path=env["PATH"])
        args = [cl, "/nologo", "/utf-8", "/std:c11", "/O2", "/LD", src,
                "/link", "/EXPORT:ltg2p_predict", "/OUT:core.dll"]
        lib = "core.dll"
    else:
        args = [env.get("CC", "cc"), "-O2", "-std=c11", "-fPIC", "-shared", src, "-o", "core.so"]
        lib = "core.so"
    subprocess.run(args, check=True, cwd=directory, env=env)
    return Path(directory) / lib


def compact(rows):
    with tempfile.TemporaryDirectory() as directory:
        lib = ctypes.CDLL(str(compile_predictor(directory)))
        try:
            result = {}
            buffer = (ctypes.c_uint8 * 256)()
            for key, seq in rows.items():
                n = lib.ltg2p_predict(key.encode("ascii"), len(key), buffer, len(buffer))
                if n <= 0:
                    raise ValueError(f"unencodable word: {key}")
                predicted = [CMU[x & 63] + (str(x >> 6) if CMU[x & 63] in BASE[24:] else "")
                             for x in buffer[:n]]
                if slots(predicted) != seq:
                    result[key] = seq
            return result
        finally:
            if sys.platform == "win32":
                import _ctypes
                _ctypes.FreeLibrary(lib._handle)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--full", action="store_true", help="retain entries equivalent to LtG2P")
    parser.add_argument("--no-device", action="store_true", help="skip extra device vocabulary")
    parser.add_argument("--output", type=Path, help="write an alternative .inc without changing the default")
    args = parser.parse_args()
    inputs = ["common_en.tsv", "required_en.tsv"]
    if not args.no_device:
        inputs.append("device_en.tsv")
    all_words = {}
    for filename in inputs:
        rows = read_words(HERE / filename)
        if not rows.keys().isdisjoint(all_words):
            raise ValueError(f"duplicate words in {filename}")
        all_words.update(rows)
    selected = all_words if args.full else compact(all_words)
    body, size = pack(selected, "lex")
    path = args.output or CORE / "common_en.inc"
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text("/* Generated by tools/common_en.py. See tools/g2p/README.md. */\n" + body,
                    encoding="ascii", newline="\n")
    print(f"{path.name}: {len(selected)} / {len(all_words)} entries, {size} bytes")


if __name__ == "__main__":
    main()
