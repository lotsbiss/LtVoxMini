"""Run the single-core LtVoxMini demo or consumer test in Espressif QEMU."""
import argparse
import json
import subprocess
import sys
import threading
from pathlib import Path


def run(build, marker, timeout=300, icount=False):
    sdk = json.loads((build / "config/sdkconfig.json").read_text(encoding="utf-8"))
    if sdk.get("IDF_TARGET") != "esp32s3" or not sdk.get("FREERTOS_UNICORE"):
        raise ValueError("Use the ESP32-S3 single-core test configuration")
    if sdk.get("SPIRAM_MODE_OCT"):
        raise ValueError("Use the quad PSRAM test configuration for QEMU")
    image = "mini-test.bin"
    subprocess.run([sys.executable, "-m", "esptool", "--chip", "esp32s3",
                    "merge-bin", "-o", image, "--pad-to-size", sdk["ESPTOOLPY_FLASHSIZE"], "@flash_args"],
                   cwd=build, check=True)
    args = ["qemu-system-xtensa", "-M", "esp32s3", "-nographic", "-no-reboot",
            "-monitor", "none", "-serial", "stdio", "-drive",
            f"file={image},if=mtd,format=raw"]
    if icount:
        print("QEMU icount enabled. Timer values are virtual and do not predict board RTF.")
        args.extend(["-icount", "shift=0,align=off,sleep=off"])
    if sdk.get("SPIRAM"):
        args.extend(["-m", "8M"])
    with subprocess.Popen(args, cwd=build, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                          stderr=subprocess.STDOUT, text=True, encoding="utf-8",
                          errors="replace") as child:
        timer = threading.Timer(timeout, child.kill)
        timer.start()
        try:
            for line in child.stdout:
                print(line.rstrip(), flush=True)
                if marker in line:
                    return
                if any(x in line for x in ("MINI TEST FAIL", "MINI EXAMPLE FAIL",
                                          "Rebooting...", "Guru Meditation Error")):
                    break
        finally:
            timer.cancel()
            if child.poll() is None:
                child.terminate()
    raise RuntimeError(f"Did not see {marker!r} in QEMU output")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build", type=Path, nargs="?", default=Path("build"))
    parser.add_argument("--expect", default="MINI EXAMPLE PASS")
    parser.add_argument("--icount", action="store_true", help="use virtual instruction time")
    options = parser.parse_args()
    run(options.build.resolve(), options.expect, icount=options.icount)
