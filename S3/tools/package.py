"""Package only the deployed component and the example's checked-in sources."""
from argparse import ArgumentParser
from pathlib import Path
from zipfile import ZipFile, ZIP_DEFLATED

ROOT = Path(__file__).resolve().parents[1]
COMPONENT = ROOT / "components" / "ltvox_mini"
PAGE = ROOT / "dist" / "LtVoxMini-S3.html"
RELEASES = ROOT / "Releases"
COMPONENT_ZIP = RELEASES / "ltvox-mini-esp32s3-component.zip"
PROJECT_ZIP = RELEASES / "LtVoxMini-S3.zip"


NOTICE_FILES = frozenset((
    "Apache-2.0.txt", "CMUdict-LICENSE.txt", "CN6-NOTICE.txt",
    "LtVox-NOTICE.txt", "ORIGIN.md", "PYPINYIN.txt",
))


def notice_files(component=COMPONENT):
    directory = component / "licenses"
    names = {p.name for p in directory.iterdir() if p.is_file()}
    if names != NOTICE_FILES:
        raise RuntimeError(f"Notice inventory mismatch, missing {sorted(NOTICE_FILES-names)}, "
                           f"unexpected {sorted(names-NOTICE_FILES)}")
    paths = [directory / name for name in sorted(names)]
    for path in paths:
        if not path.read_text(encoding="utf-8-sig").strip():
            raise RuntimeError("Empty notice: " + path.name)
    return paths


def files():
    notices = notice_files()
    yield from ("README.md", "CMakeLists.txt", "include/ltvox_mini.h", "fast_tables.py",
                "models/fast/01.lva", "models/fast/02.lva", "models/fast/03.lva",
                "src/ltvox_mini.c", "src/normalize.cpp", "src/assets.S", "src/s3_kernels.S", "models/voice.s64")
    for path in notices:
        yield path.relative_to(COMPONENT).as_posix()
    for path in sorted((COMPONENT / "src/core").iterdir()):
        if path.suffix in (".c", ".h", ".inc"):
            yield path.relative_to(COMPONENT).as_posix()


def package(output_dir=RELEASES):
    if not PAGE.is_file() or not PAGE.stat().st_size:
        raise FileNotFoundError(f"Missing {PAGE}. Run python web/build.py first.")
    names = tuple(files())
    output_dir = Path(output_dir).resolve()
    output_dir.mkdir(parents=True, exist_ok=True)
    component_zip = output_dir / COMPONENT_ZIP.name
    project_zip = output_dir / PROJECT_ZIP.name
    with ZipFile(component_zip, "w", ZIP_DEFLATED) as out:
        for name in names:
            out.write(COMPONENT / name, "ltvox_mini/" + name)
    with ZipFile(project_zip, "w", ZIP_DEFLATED) as out:
        for name in (".gitignore", ".gitattributes", "CMakeLists.txt", "README.md",
                     "sdkconfig.defaults", "main/CMakeLists.txt", "main/main.c",
                     "tools/package.py", "tools/qemu_app.py", "tools/test_component.py",
                     "tools/test_math.py", "tests/board/xtensa_math.inc",
                     "tools/technical_en.py", "tools/technical_en.tsv",
                     "tools/common_en.py", "tools/common_en.tsv", "tools/required_en.tsv", "tools/device_en.tsv",
                     "tools/g2p/README.md", "tools/g2p/align.cpp", "tools/g2p/train.cpp",
                     "tools/g2p/build.cmd", "tools/g2p/split.py", "tools/g2p/generate.py",
                     "tools/g2p/bench.py", "tools/g2p/check.c", "tools/g2p/corpus.h",
                     "tests/consumer/CMakeLists.txt", "tests/consumer/sdkconfig.defaults",
                     "tests/consumer/main/CMakeLists.txt", "tests/consumer/main/main.cpp",
                     "tests/consumer/main/fixtures.h", "tests/board/CMakeLists.txt",
                     "tests/board/partitions.csv", "tests/board/sdkconfig.defaults",
                     "tests/board/main/main.c", "tests/board/main/CMakeLists.txt",
                     "tests/board/main/corpus.h",
                     "tools/check_utmos.py", "tests/board/PROFILE.md",
                     "tests/board/renderer_test.c", "tests/board/validation.txt",
                     "tests/board/quality-independent.csv",
                     "tests/board/s3.csv", "tests/board/s3-repeats.csv", "tests/board/s3-controls.csv",
                     "tests/board/profile_ops.py", "tests/board/fast.json", "tests/board/measure.py"):
            out.write(ROOT / name, "LtVoxMini-S3/" + name)
        out.write(PAGE, "LtVoxMini-S3/dist/" + PAGE.name)
        for path in sorted((ROOT / "web").iterdir()):
            if path.is_file() and (path.name=="new" or path.suffix in {".md",".js",".cjs",".c",".h",".css",".html",".py"}):
                out.write(path, "LtVoxMini-S3/web/" + path.name)
        for name in names:
            out.write(COMPONENT / name, "LtVoxMini-S3/components/ltvox_mini/" + name)
    print(component_zip)
    print(project_zip)


if __name__ == "__main__":
    parser = ArgumentParser(description=__doc__)
    parser.add_argument("--output-dir", type=Path, default=RELEASES,
                        help="Destination for ZIP files (default: S3/Releases)")
    package(parser.parse_args().output_dir)
