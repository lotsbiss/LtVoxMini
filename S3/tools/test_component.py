"""Build an independent C++ app using only the component ZIP, then check QEMU."""
from pathlib import Path
import argparse
import json
import os
import shutil
import subprocess
import sys
import tempfile
from zipfile import ZipFile

from package import ROOT, COMPONENT_ZIP
from qemu_app import run


def test(psram, scalar, midpoint, archive_path=COMPONENT_ZIP):
    if not archive_path.is_file():
        raise FileNotFoundError(f'Missing component ZIP: {archive_path}. Run tools/package.py or pass --zip PATH.')
    idf = Path(os.environ["IDF_PATH"]) / "tools" / "idf.py"
    with tempfile.TemporaryDirectory(prefix="ltvox_mini_") as path:
        app = Path(path)
        src = ROOT / "tests/consumer"
        for name in ("CMakeLists.txt", "sdkconfig.defaults", "main/CMakeLists.txt",
                     "main/main.cpp", "main/fixtures.h"):
            (app / name).parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(src / name, app / name)
        with ZipFile(archive_path) as archive:
            archive.extractall(app / "components")
        if not (app / "components/ltvox_mini/CMakeLists.txt").is_file():
            raise RuntimeError("Missing ltvox_mini component")
        if psram:
            with (app / "sdkconfig.defaults").open("a", encoding="utf-8") as file:
                file.write("CONFIG_SPIRAM=y\nCONFIG_SPIRAM_MODE_QUAD=y\n"
                           "CONFIG_SPIRAM_USE_CAPS_ALLOC=y\n")
        opt = "OFF" if scalar else "ON"
        subprocess.run([sys.executable, str(idf), "-DLTVOX_MINI_S3_OPT=" + opt,
                        "-DLTVOX_MINI_MIDPOINT=" + ("ON" if midpoint else "OFF"), "build"],
                       cwd=app, check=True)
        cache = (app / "build/CMakeCache.txt").read_text(encoding="utf-8")
        for name, value in (("LTVOX_MINI_S3_OPT", opt),
                            ("LTVOX_MINI_MIDPOINT", "ON" if midpoint else "OFF")):
            if not any(line.startswith(name + ":") and line.endswith("=" + value)
                       for line in cache.splitlines()):
                raise RuntimeError(f"Unexpected configuration for {name}")
        sdk = json.loads((app / "build/config/sdkconfig.json").read_text(encoding="utf-8"))
        if bool(sdk.get("SPIRAM")) != psram:
            raise RuntimeError("Built with the wrong memory configuration")
        run(app / "build", "MINI TEST PASS", timeout=360)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--zip", dest="archive_path", type=Path, default=COMPONENT_ZIP,
                        help="use a component ZIP from a custom package directory")
    parser.add_argument("--psram", action="store_true", help="use QEMU quad PSRAM")
    parser.add_argument("--scalar", action="store_true", help="run the portable C kernels with the same voice files")
    parser.add_argument("--no-midpoint", action="store_true", help="disable midpoint refinement")
    args = parser.parse_args()
    test(args.psram, args.scalar, not args.no_midpoint, args.archive_path)
