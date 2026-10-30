"""Build the PA bench bins: 7 TX power levels x (U5A5 single radio, U535 SMPS dual radio).

Bins land in bin/<out>/<535|5a5>/<level>/puretone_<dongle|headset>_<platform>_<level>.bin
(default out: pa_power).

Usage: build_pa_levels.py [--platform 5a5|535] [--fb 0..3] [--out <folder under bin>]
  --fb   audio fallback rung to lock the bins on (default 3, the bottom rung).
Run from the repo root with the pixi spark-sdk env on PATH (or let this script add it).
"""
import argparse
import os
import shutil
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

LEVELS = ["default", "dec1", "dec2", "dec3", "inc1", "inc2", "inc3"]

# platform tag -> [(preset, bins to collect)]. The U535 dual-radio headset pairs with a single-radio dongle.
PLATFORMS = {
    "u5a5": [("puretone-headset-quasar-u5a5-slave-rjf", ["puretone_dongle", "puretone_headset"])],
    "u535_smps_dual": [
        ("puretone-headset-quasar-u535-dualradio-master-std-nocodec-smps", ["puretone_headset"]),
        ("puretone-headset-quasar-u535-slave-std-nocodec-smps", ["puretone_dongle"]),
    ],
}

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "bin", "pa_power")
FB_MODE = 3
ENV_DIR = os.path.join(ROOT, ".pixi", "envs", "spark-sdk")
ENV = dict(os.environ)
ENV["PATH"] = os.pathsep.join(
    [os.path.join(ENV_DIR, "Library", "bin"), os.path.join(ENV_DIR, "bin"), ENV["PATH"]]
)
CMAKE = shutil.which("cmake", path=ENV["PATH"])


def build(job):
    plat, preset, bins, level = job
    bdir = os.path.join("build", f"pa_{plat}_{level}_fb{FB_MODE}_{bins[0].split('_')[-1]}")
    log = os.path.join(ROOT, bdir + ".log")
    with open(log, "w") as lf:
        for cmd in (
            [CMAKE, f"--preset={preset}", "-G", "Ninja", "-B", bdir, f"-DTX_PA_LEVEL={level}", f"-DTX_PA_FB_MODE={FB_MODE}"],
            [CMAKE, "--build", bdir],
        ):
            if subprocess.run(cmd, cwd=ROOT, env=ENV, stdout=lf, stderr=subprocess.STDOUT).returncode:
                return f"FAILED {plat} {level} {preset} (see {log})"
    for name in bins:
        src = os.path.join(ROOT, bdir, "app", "example", "puretone_headset", name + ".bin")
        dst = os.path.join(OUT, "5a5" if plat == "u5a5" else "535", level)
        os.makedirs(dst, exist_ok=True)
        shutil.copy2(src, os.path.join(dst, f"{name}_{plat}_{level}.bin"))
    return None


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("--platform", choices=["5a5", "535"], help="build only this platform (default both)")
    ap.add_argument("--fb", type=int, choices=range(4), default=3)
    ap.add_argument("--out", default="pa_power", help="output folder under bin/")
    args = ap.parse_args()
    FB_MODE = args.fb
    OUT = os.path.join(ROOT, "bin", args.out)
    os.makedirs(OUT, exist_ok=True)
    keep = {"5a5": "u5a5", "535": "u535_smps_dual"}.get(args.platform)
    jobs = [(p, preset, bins, lv) for lv in LEVELS for p, lst in PLATFORMS.items() for preset, bins in lst
            if keep is None or p == keep]
    with ThreadPoolExecutor(max_workers=3) as ex:
        errors = [e for e in ex.map(build, jobs) if e]
    print("\n".join(errors) if errors else f"OK: bins in {OUT}")
    sys.exit(1 if errors else 0)
