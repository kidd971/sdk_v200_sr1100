#!/usr/bin/env python3
"""Cut a release package for puretone_unidirectional from one preset, in a fresh build directory.

What this exists to prevent, all of which have shipped at least once:

  * A cache variable set once on build/<preset>/ lives there forever, so a stale
    -DFW_VERSION_RELEASE (or I2S_FMT_DEFAULT, FALLBACK_FORCE_MODE, ...) silently stamps every
    later build in that directory. This script always configures a NEW directory.
  * A binary whose version string was assumed, not read. Every image is searched for
    "+FW_VERSION: " and compared with the version asked for; a mismatch is a hard failure.
  * A package nobody can trace back to source. MANIFEST.md records the git commit and whether the
    tree was dirty, and the script refuses a dirty tree unless told otherwise.

It does NOT run anything on hardware. The MANIFEST has an empty "Verified" section on purpose:
write down what was actually run, not what was meant to be.

Run it through pixi so cmake / ninja / the arm toolchain are on PATH:

  ./.pixi/bin/pixi.exe run python script/make_release.py unidir-u535-smps-slave-std-SR-set-H rc7

Output lands in bin/<compact version>_<preset>/ (bin/ is gitignored). Keep that folder suffix equal to
FW_VERSION_RELEASE.
"""

import argparse
import hashlib
import re
import shutil
import subprocess
import sys
from datetime import date
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent

# Only the version SDK half is spelled out here; fw_version.h owns it and is read below.
APP_DIR = Path("app/example/puretone_unidirectional")
ROLES = (
    ("coordinator", "DG_coord"),
    ("node", "HS_node"),
)

# Cache variables that mean "this build is an experiment arm". None of them may be in a release
# directory; the script fails if any is present, because a leftover one looks like a correct build.
ARM_KNOBS = (
    "FALLBACK_FORCE_MODE",
    "FALLBACK_PIN_AT_BOTTOM",
    "FBK4_TX_POWER_REF",
    "FB4_PWR_WIDTH",
    "FB4_PWR_GAIN",
    "TX_PULSE_WIDTH_MAX",
    "ACK_TX_POWER_MAX",
    "SR1100_PULSE_COUNT",
    "SWC_TIMESLOT_US",
    "DG_DATA_FIRST",
    "CERTIF_FORCE_MODE",
    "SINE_INJECT_DG",
    "SINE_INJECT_HS",
    "MAIN_CHANNEL_ALLOW_96K",
    "STATS_VERBOSE",
    "MULTI_RADIO_FORCE",
    "SWC_SINGLE_RADIO_ID",
    "CONSOLE_ON_CDC",
    "DEBUG_IO_TXEN",
)
# Knobs the preset legitimately sets; shown in the MANIFEST so the package says what it is.
SHOWN_KNOBS = (
    "I2S_MASTER_MODE",
    "I2S_FMT_DEFAULT",
    "NO_CODEC",
    "U535_PWR_LDO",
    "NODE_ISI_MITIG",
    "MULTI_TRANSCEIVER",
    "FW_VERSION_RELEASE",
)


def run(cmd, **kw):
    print("+ " + " ".join(str(c) for c in cmd), flush=True)
    subprocess.run(cmd, check=True, cwd=REPO, **kw)


def git(*args):
    return subprocess.run(["git", *args], cwd=REPO, check=True, capture_output=True, text=True).stdout.strip()


def read_cache(cache_path):
    cache = {}
    for line in cache_path.read_text(encoding="utf-8", errors="replace").splitlines():
        m = re.match(r"^([A-Za-z0-9_]+):[A-Z]+=(.*)$", line)
        if m:
            cache[m.group(1)] = m.group(2)
    return cache


def sdk_version():
    text = (REPO / "app/common/fw_version/fw_version.h").read_text(encoding="utf-8")
    m = re.search(r'#define\s+FW_VERSION_SDK\s+"([^"]+)"', text)
    if not m:
        sys.exit("cannot find FW_VERSION_SDK in fw_version.h")
    return m.group(1)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("preset", help="configure-preset name, e.g. unidir-u535-smps-slave-std-SR-set-H")
    ap.add_argument("release", help="release suffix, e.g. rc7 (a leading underscore is added if missing)")
    ap.add_argument("--allow-dirty", action="store_true", help="package a tree with uncommitted changes")
    ap.add_argument("--keep-build", action="store_true", help="reuse build/rel-... if it already exists")
    args = ap.parse_args()

    release = args.release if args.release.startswith("_") else "_" + args.release
    sdk = sdk_version()
    full = sdk + release  # v2.4.1_rc7, the string the image must carry
    compact = sdk.replace(".", "") + release.lstrip("_")  # v241rc7
    build_dir = Path("build") / f"rel-{compact}-{args.preset}"
    out_dir = REPO / "bin" / f"{compact}_{args.preset}"

    presets = (REPO / "CMakePresets.json").read_text(encoding="utf-8")
    if f'"name": "{args.preset}"' not in presets:
        sys.exit(f"preset '{args.preset}' is not in CMakePresets.json")

    commit = git("rev-parse", "--short", "HEAD")
    subject = git("log", "-1", "--format=%s")
    branch = git("rev-parse", "--abbrev-ref", "HEAD")
    dirty = [l for l in git("status", "--porcelain").splitlines() if not l.startswith("??")]
    if dirty and not args.allow_dirty:
        sys.exit("working tree has uncommitted changes (the MANIFEST commit would not identify the source):\n  "
                 + "\n  ".join(dirty) + "\ncommit them, or pass --allow-dirty and accept the package says so.")

    if (REPO / build_dir).exists() and not args.keep_build:
        print(f"removing stale {build_dir}")
        shutil.rmtree(REPO / build_dir)

    run(["cmake", f"--preset={args.preset}", "-B", str(build_dir), "-G", "Ninja",
         f"-DFW_VERSION_RELEASE={release}"])
    run(["cmake", "--build", str(build_dir)])

    cache = read_cache(REPO / build_dir / "CMakeCache.txt")
    leaked = [k for k in ARM_KNOBS if k in cache and cache[k] not in ("", "0", "OFF")]
    if leaked:
        sys.exit("experiment knobs present in the cache, not a shipping configuration: "
                 + ", ".join(f"{k}={cache[k]}" for k in leaked))
    if cache.get("FW_VERSION_RELEASE") != release:
        sys.exit(f"cache FW_VERSION_RELEASE={cache.get('FW_VERSION_RELEASE')!r}, wanted {release!r}")

    out_dir.mkdir(parents=True, exist_ok=True)
    rows = []
    for target, tag in ROLES:
        src = REPO / build_dir / APP_DIR / f"puretone_unidirectional_{target}.bin"
        if not src.exists():
            # The DG is single-radio only; a dual-radio preset has no coordinator. Say so, don't hide it.
            print(f"note: {src.name} not produced by this preset, skipped")
            continue
        data = src.read_bytes()
        found = {m.decode() for m in re.findall(rb"\+FW_VERSION: ([^\x00\r\n]+)", data)}
        if found != {full}:
            sys.exit(f"{src.name}: version string in the image is {sorted(found) or 'absent'}, wanted {full}")
        dst = out_dir / f"{compact}_{args.preset}_{tag}.bin"
        shutil.copyfile(src, dst)
        rows.append((dst.name, hashlib.md5(data).hexdigest()[:12], len(data)))
        print(f"ok  {dst.name}  {full}  md5 {rows[-1][1]}")

    if not rows:
        sys.exit("no binaries were packaged")
    if len({r[1] for r in rows}) != len(rows):
        sys.exit("two role images have the same MD5 -- the role split did not happen")

    knob_lines = "\n".join(f"| `{k}` | `{cache[k]}` |" for k in SHOWN_KNOBS if k in cache)
    file_lines = "\n".join(f"| `{n}` | `{h}` | {s} |" for n, h, s in rows)
    manifest = f"""# {full} -- {args.preset}

| | |
|---|---|
| Git commit | `{commit}` (`{subject}`) |
| Branch | `{branch}` |
| Working tree | {'**DIRTY** -- ' + str(len(dirty)) + ' tracked file(s) modified' if dirty else 'clean'} |
| Preset | `{args.preset}` |
| Build directory | `{build_dir.as_posix()}` (fresh; configured once, for this package) |
| Packaged | {date.today().isoformat()} |
| Version string | `{full}` -- read back out of every image, not assumed |

## What the preset sets

| Cache variable | Value |
|---|---|
{knob_lines}

No experiment knob (`FALLBACK_FORCE_MODE`, `FB4_PWR_*`, `FBK4_TX_POWER_REF`, `TX_PULSE_WIDTH_MAX`,
`CERTIF_FORCE_MODE`, ... ) is present in this build's cache; the power table is the source default.

## Files

| Binary | MD5 (first 12) | Bytes |
|---|---|---|
{file_lines}

## Verified

_Nothing is recorded here by the script. List what was actually run on hardware, with the date and the
boards, before this package is handed over._
"""
    (out_dir / "MANIFEST.md").write_text(manifest, encoding="utf-8")
    print(f"\npackage: {out_dir}")


if __name__ == "__main__":
    main()
