"""Build the pairing-diagnostic bins: stock radio tables, PAIR DIAG line on every pairing outcome.

Bins land in bin/<out>/<535|5a5>/puretone_<dongle|headset>_<platform>_pairdiag.bin (default out: pair_diag),
plus a MANIFEST.md naming the commit and how to read the PAIR DIAG line.

No TX_PA_LEVEL: pairing runs on the pairing module's own fixed channel/pulse settings, so the PA power rows
do not touch it. The banner's release tag is stamped "pairdiag" so a bench log says which image it came from.

Usage: build_pair_diag.py [--platform 5a5|535] [--out <folder under bin>]
Run from the repo root; the script adds the pixi spark-sdk env to PATH itself.
"""
import argparse
import os
import shutil
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

# platform tag -> [(preset, bins to collect)]. Mirrors build_pa_levels.py, plus the single-radio U535 HS.
PLATFORMS = {
    "u5a5": [("puretone-headset-quasar-u5a5-slave-rjf", ["puretone_dongle", "puretone_headset"])],
    "u535_smps": [
        ("puretone-headset-quasar-u535-slave-std-nocodec-smps", ["puretone_dongle"]),
        ("puretone-headset-quasar-u535-master-std-nocodec-smps-hs", ["puretone_headset"]),
    ],
    "u535_smps_dual": [
        ("puretone-headset-quasar-u535-dualradio-master-std-nocodec-smps", ["puretone_headset"]),
    ],
}
TAG = "pairdiag"

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ENV_DIR = os.path.join(ROOT, ".pixi", "envs", "spark-sdk")
ENV = dict(os.environ)
ENV["PATH"] = os.pathsep.join(
    [os.path.join(ENV_DIR, "Library", "bin"), os.path.join(ENV_DIR, "bin"), ENV["PATH"]]
)
CMAKE = shutil.which("cmake", path=ENV["PATH"])


def build(job):
    plat, preset, bins, out = job
    bdir = os.path.join("build", f"{TAG}_{plat}_{bins[0].split('_')[-1]}")
    log = os.path.join(ROOT, bdir + ".log")
    with open(log, "w") as lf:
        for cmd in (
            [CMAKE, f"--preset={preset}", "-G", "Ninja", "-B", bdir, f"-DAT_CMD_CORE_RELEASE_TAG={TAG}"],
            [CMAKE, "--build", bdir],
        ):
            if subprocess.run(cmd, cwd=ROOT, env=ENV, stdout=lf, stderr=subprocess.STDOUT).returncode:
                return f"FAILED {plat} {preset} (see {log})"
    for name in bins:
        src = os.path.join(ROOT, bdir, "app", "example", "puretone_headset", name + ".bin")
        dst = os.path.join(out, "5a5" if plat == "u5a5" else "535")
        os.makedirs(dst, exist_ok=True)
        shutil.copy2(src, os.path.join(dst, f"{name}_{plat}_{TAG}.bin"))
    return None


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("--platform", choices=["5a5", "535"], help="build only this platform (default both)")
    ap.add_argument("--out", default="pair_diag", help="output folder under bin/")
    args = ap.parse_args()
    out = os.path.join(ROOT, "bin", args.out)
    os.makedirs(out, exist_ok=True)
    jobs = [(p, preset, bins, out) for p, lst in PLATFORMS.items() for preset, bins in lst
            if args.platform is None or p.startswith("u" + args.platform)]
    with ThreadPoolExecutor(max_workers=3) as ex:
        errors = [e for e in ex.map(build, jobs) if e]
    print("\n".join(errors) if errors else f"OK: bins in {out}")
    sys.exit(1 if errors else 0)
