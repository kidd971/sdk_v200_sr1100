#!/usr/bin/env python3
"""Cut a release package for puretone_unidirectional from one or more presets, each in a fresh build directory.

What this exists to prevent, all of which have shipped at least once:

  * A cache variable set once on build/<preset>/ lives there forever, so a stale
    -DFW_VERSION_RELEASE (or I2S_FMT_DEFAULT, FALLBACK_FORCE_MODE, ...) silently stamps every
    later build in that directory. This script always configures a NEW directory per preset.
  * A binary whose version string was assumed, not read. Every image is searched for
    "+FW_VERSION: " and compared with the version asked for; a mismatch is a hard failure.
  * A package nobody can trace back to source. MANIFEST.md records the git commit and whether the
    tree was dirty, and the script refuses a dirty tree unless told otherwise.

It does NOT run anything on hardware. The MANIFEST has an empty "Verified" section on purpose:
write down what was actually run, not what was meant to be.

Run it through pixi so cmake / ninja / the arm toolchain are on PATH. One preset:

  ./.pixi/bin/pixi.exe run python script/make_release.py rc7 unidir-u535-smps-slave-std-SR-set-H

A customer package that spans boards takes several presets and a name for the folder:

  ./.pixi/bin/pixi.exe run python script/make_release.py rc7 --name H \\
      unidir-u5a5-rjf-single-radio-isi1 unidir-u535-smps-slave-std-SR-set-H

Output lands in bin/Puretone_gen2_<version>/ (bin/ is gitignored), the folder name every earlier package
used, with one flat sub-folder per board (u5a5, u535_smps, u535_ldo); --name is only the title in MANIFEST.md.

Images are named for whoever is picking one off a disk, not for the build: <family>-DG.bin,
<family>-SR_HS.bin, <family>-DR_HS.bin, where <family> is the preset name with its role and radio-count
tokens (DG, HS, SR, DR, single-radio, dual-radio) removed -- so unidir-u535-ldo-DG, -HS-single-radio and
-HS-dual-radio land as unidir-u535-ldo-DG.bin, unidir-u535-ldo-SR_HS.bin and unidir-u535-ldo-DR_HS.bin.
A preset whose name carries a DG token ships only its coordinator and an HS token only its node: the
other image such a preset also builds is the OTHER role's I2S clocking (a u535 DG preset's node is an
I2S-slave HS), and under the old <preset>_<role> naming it sat in the package looking like a real HS.
Two presets that map to the same image name is an error, not an overwrite.

Certification presets (a "cert" token in the name: unidir-u5a5-rjf-cert-DG, ...-cert-HS, ...-cert-HS-r2) are
packaged by the same command but never beside a product image: a cert image boots into certification mode,
pairs with nothing and plays nothing, and next to a product image it is indistinguishable until it is on a
board. So a run that names a cert preset must name only cert presets, and lands in a flat cert/ sub-folder of
the package -- bin/Puretone_gen2_<version>/cert/ -- with its own MANIFEST.md there, so the package's own
MANIFEST (and whatever was hand-written into its Verified section) is left alone. The knobs
that make a build a cert build -- CERTIF_FORCE_MODE, FALLBACK_FORCE_MODE, SWC_SINGLE_RADIO_ID -- are
experiment knobs everywhere else and still refused there; a cert preset must carry CERTIF_FORCE_MODE, and a
cert DG must also pin the ladder, because the cert payload cap is sized for one rung and a step down
mid-measurement would change the frame on the air.

  ./.pixi/bin/pixi.exe run python script/make_release.py rc8 --name H-cert \\
      unidir-u535-smps-slave-std-set-H-cert-DG unidir-u535-smps-slave-std-set-H-cert-HS
"""

import argparse
import hashlib
import json
import re
import shutil
import subprocess
import sys
from datetime import date
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent

APP_DIR = Path("app/example/puretone_unidirectional")
ROLES = (
    ("coordinator", "DG"),
    ("node", "HS"),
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
    "BOOT_RECONNECT_REPAIR_MS",
)
# The knobs that make a certification build. Refused like any other ARM_KNOB in a product preset; required
# (CERTIF_FORCE_MODE) or allowed in a preset whose name carries the "cert" token.
CERT_KNOBS = ("CERTIF_FORCE_MODE", "FALLBACK_FORCE_MODE", "SWC_SINGLE_RADIO_ID")
# Knobs the preset legitimately sets; shown in the MANIFEST so the package says what it is. The three cert
# knobs are only ever present in a cert build's cache, so listing them here costs a product MANIFEST nothing.
SHOWN_KNOBS = (
    "MCU_VARIANT",
    "I2S_MASTER_MODE",
    "I2S_FMT_DEFAULT",
    "NO_CODEC",
    "U535_PWR_LDO",
    "NODE_ISI_MITIG",
    "CONSOLE_SILENT",
    "HS_CDC_RESAMPLE",
    "SAI_SLAVE_MCLK_OUT",
    "MULTI_TRANSCEIVER",
    "FW_VERSION_RELEASE",
    "CERTIF_FORCE_MODE",
    "FALLBACK_FORCE_MODE",
    "SWC_SINGLE_RADIO_ID",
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


def board_dir(cache):
    """Sub-folder for one board family, from the build's own cache: u5a5, u535_smps, u535_ldo."""
    # The quasar (u5a5) base preset sets no MCU_VARIANT at all; only the u535 base does.
    mcu = cache.get("MCU_VARIANT", "u5a5").lower()
    if mcu == "u535":
        mcu += "_ldo" if cache.get("U535_PWR_LDO", "1") == "1" else "_smps"
    return mcu


ROLE_TOKENS = {"DG", "HS", "SR", "DR", "single-radio", "dual-radio"}


def image_family(preset):
    """Preset name minus its role and radio-count tokens: what all images of one board setting share."""
    tokens, out, i = preset.split("-"), [], 0
    while i < len(tokens):
        pair = "-".join(tokens[i:i + 2])
        if pair in ROLE_TOKENS:
            i += 2
            continue
        if tokens[i] not in ROLE_TOKENS:
            out.append(tokens[i])
        i += 1
    return "-".join(out)


def preset_roles(preset):
    """Which of a preset's images ship: a DG token means coordinator only, an HS token node only, else both."""
    tokens = set(preset.split("-"))
    if "DG" in tokens:
        return ("coordinator",)
    if "HS" in tokens:
        return ("node",)
    return ("coordinator", "node")


def is_cert(preset):
    """A certification preset: boots into cert mode, ships flat in the package's cert/, never beside a product image."""
    return "cert" in preset.split("-")


def cert_preset_parts(preset):
    """(visible parent preset, this preset's own cacheVariables) for a hidden cert preset in CMakePresets.json."""
    presets = {c["name"]: c for c in json.loads((REPO / "CMakePresets.json").read_text(encoding="utf-8"))["configurePresets"]}
    entry = presets[preset]
    parents = entry.get("inherits", [])
    if len(parents) != 1 or presets[parents[0]].get("hidden", False):
        sys.exit(f"{preset}: a cert preset must inherit exactly one VISIBLE product preset (it is configured through "
                 f"that parent), found {parents}")
    return parents[0], entry.get("cacheVariables", {})


def image_name(preset, target, cache):
    if target == "coordinator":
        tag = "DG"
    else:
        tag = "DR_HS" if cache.get("MULTI_TRANSCEIVER") == "DUAL_TRANSCEIVER" else "SR_HS"
    return f"{image_family(preset)}-{tag}.bin"


def build_one(preset, release, full, compact, out_dir, keep_build):
    """Build one preset in a fresh directory, verify it, copy its images. Returns (build_dir, cache, rows)."""
    build_dir = Path("build") / f"rel-{compact}-{preset}"
    if (REPO / build_dir).exists() and not keep_build:
        print(f"removing stale {build_dir}")
        shutil.rmtree(REPO / build_dir)

    configure = ["cmake", f"--preset={preset}", "-B", str(build_dir), "-G", "Ninja", f"-DFW_VERSION_RELEASE={release}"]
    if is_cert(preset):
        # CMake refuses to configure a hidden preset, and the cert presets are hidden so they stay out of the
        # picker. Each one is a visible product preset plus its own cache variables, so configure the parent
        # and pass those variables on the command line. This is the one place the script adds a -D, and only
        # for the variables written in CMakePresets.json -- nothing comes from the caller.
        parent, own = cert_preset_parts(preset)
        configure = ["cmake", f"--preset={parent}", "-B", str(build_dir), "-G", "Ninja",
                     f"-DFW_VERSION_RELEASE={release}"] + [f"-D{k}={v}" for k, v in own.items()]
    run(configure)
    run(["cmake", "--build", str(build_dir)])

    cache = read_cache(REPO / build_dir / "CMakeCache.txt")
    cert = is_cert(preset)
    leaked = [k for k in ARM_KNOBS if k in cache and cache[k] not in ("", "0", "OFF")
              and not (cert and k in CERT_KNOBS)]
    if leaked:
        sys.exit(f"{preset}: experiment knobs present in the cache, not a shipping configuration: "
                 + ", ".join(f"{k}={cache[k]}" for k in leaked))
    wanted = preset_roles(preset)
    if cert:
        if cache.get("CERTIF_FORCE_MODE") not in ("1", "2", "3", "4", "5"):
            sys.exit(f"{preset}: a cert preset must set CERTIF_FORCE_MODE to 1..5, cache has "
                     f"{cache.get('CERTIF_FORCE_MODE')!r}")
        if "coordinator" in wanted and cache.get("FALLBACK_FORCE_MODE", "") in ("", "-1"):
            sys.exit(f"{preset}: a cert DG must pin the ladder (FALLBACK_FORCE_MODE): the cert payload cap is "
                     "sized for one rung, and a step down mid-measurement changes the frame on the air")
    if cache.get("FW_VERSION_RELEASE") != release:
        sys.exit(f"{preset}: cache FW_VERSION_RELEASE={cache.get('FW_VERSION_RELEASE')!r}, wanted {release!r}")

    rows = []
    for target, tag in ROLES:
        src = REPO / build_dir / APP_DIR / f"puretone_unidirectional_{target}.bin"
        if target not in wanted:
            # Built, but it is the other role's I2S clocking (a u535 DG preset's node is an I2S-slave HS).
            # Leaving it in the package is how a silent link gets flashed. Say so, don't ship it.
            print(f"note: {preset}: {src.name} is a by-product of a {wanted[0]}-only preset, not shipped")
            continue
        if not src.exists():
            # The DG is single-radio only; a dual-radio preset has no coordinator. Say so, don't hide it.
            print(f"note: {preset}: {src.name} not produced by this preset, skipped")
            continue
        data = src.read_bytes()
        found = {m.decode() for m in re.findall(rb"\+FW_VERSION: ([^\x00\r\n]+)", data)}
        if found != {full}:
            sys.exit(f"{preset}: {src.name} carries version {sorted(found) or 'absent'}, wanted {full}")
        # Product images split by board; cert images lie flat in cert/ (their family names already say the board).
        sub = "" if cert else board_dir(cache)
        (out_dir / sub).mkdir(parents=True, exist_ok=True)
        dst = out_dir / sub / image_name(preset, target, cache)
        rel = dst.relative_to(out_dir).as_posix()
        if dst.exists():
            sys.exit(f"{preset}: {rel} already exists in this package (another preset maps to the "
                     f"same image name, or the folder is stale -- delete {out_dir.relative_to(REPO).as_posix()} and rerun)")
        shutil.copyfile(src, dst)
        rows.append((preset, rel, hashlib.md5(data).hexdigest()[:12], len(data)))
        print(f"ok  {rel}  {full}  md5 {rows[-1][2]}")

    if not rows:
        sys.exit(f"{preset}: no binaries were produced")
    return build_dir, cache, rows


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("release", help="release suffix, e.g. rc7 (a leading underscore is added if missing)")
    ap.add_argument("presets", nargs="+", help="configure-preset name(s)")
    ap.add_argument("--name", help="title for MANIFEST.md, e.g. the customer; defaults to the preset names")
    ap.add_argument("--folder-suffix", help="appended to the package folder, e.g. off_dbg_msg -> "
                    "Puretone_gen2_v2.4.1_rc7_off_dbg_msg; use it when the same version has two variants")
    ap.add_argument("--allow-dirty", action="store_true", help="package a tree with uncommitted changes")
    ap.add_argument("--keep-build", action="store_true", help="reuse build/rel-... if it already exists")
    args = ap.parse_args()

    if len(set(args.presets)) != len(args.presets):
        sys.exit("the same preset is listed twice")
    name = args.name or ", ".join(args.presets)

    certs = [p for p in args.presets if is_cert(p)]
    if certs and len(certs) != len(args.presets):
        sys.exit("cert presets and product presets do not share a package -- a cert image pairs with nothing and "
                 "looks like a product image until it is on a board. Run them separately.")
    suffix = args.folder_suffix or ""

    release = args.release if args.release.startswith("_") else "_" + args.release
    sdk = sdk_version()
    full = sdk + release  # v2.4.1_rc7, the string every image must carry
    compact = sdk.replace(".", "") + release.lstrip("_")  # v241rc7
    out_dir = REPO / "bin" / (f"Puretone_gen2_{full}" + (f"_{suffix}" if suffix else ""))
    if certs:
        out_dir = out_dir / "cert"

    known = (REPO / "CMakePresets.json").read_text(encoding="utf-8")
    for p in args.presets:
        if f'"name": "{p}"' not in known:
            sys.exit(f"preset '{p}' is not in CMakePresets.json")

    commit = git("rev-parse", "--short", "HEAD")
    subject = git("log", "-1", "--format=%s")
    branch = git("rev-parse", "--abbrev-ref", "HEAD")
    dirty = [l for l in git("status", "--porcelain").splitlines() if not l.startswith("??")]
    if dirty and not args.allow_dirty:
        sys.exit("working tree has uncommitted changes (the MANIFEST commit would not identify the source):\n  "
                 + "\n  ".join(dirty) + "\ncommit them, or pass --allow-dirty and accept the package says so.")

    out_dir.mkdir(parents=True, exist_ok=True)
    sections = []
    all_rows = []
    for preset in args.presets:
        build_dir, cache, rows = build_one(preset, release, full, compact, out_dir, args.keep_build)
        all_rows += rows
        knobs = "\n".join(f"| `{k}` | `{cache[k]}` |" for k in SHOWN_KNOBS if k in cache)
        sections.append(f"""### `{preset}`

Build directory `{build_dir.as_posix()}` (fresh; configured once, for this package).

| Cache variable | Value |
|---|---|
{knobs}
""")

    md5s = [r[2] for r in all_rows]
    if len(set(md5s)) != len(md5s):
        sys.exit("two images in this package have the same MD5 -- a role or board split did not happen")

    file_lines = "\n".join(f"| `{n}` | `{p}` | `{h}` | {s} |" for p, n, h, s in all_rows)
    if certs:
        knob_note = """**CERTIFICATION PACKAGE -- these are not product images.** Every image boots straight into
certification mode (`CERTIF_FORCE_MODE`): hard-coded addresses, no pairing, no flash record, no boot reconnect,
no AT, no buttons; the Wireless Core transmits at maximum power with emulated acknowledgements, so each board
runs alone. Schedule, connections, modulation and FEC are the product's. A DG image (mode 2, 48 kHz 24-bit) also
pins the fallback ladder (`FALLBACK_FORCE_MODE`) so the frame length cannot change during a measurement; an HS
image (mode 5) transmits its 10 ms data packet only, which is the only TX an HS has. An I2S-slave DG puts audio
frames on the air only while an external I2S master clocks it. The RGB LED blinks while the main loop is alive
(green DG, blue HS)."""
    else:
        knob_note = """No experiment knob (`FALLBACK_FORCE_MODE`, `FB4_PWR_*`, `FBK4_TX_POWER_REF`, `TX_PULSE_WIDTH_MAX`,
`CERTIF_FORCE_MODE`, ... ) is present in any build's cache; the power table is the source default."""
    manifest = f"""# {full} -- {name}

| | |
|---|---|
| Git commit | `{commit}` (`{subject}`) |
| Branch | `{branch}` |
| Working tree | {'**DIRTY** -- ' + str(len(dirty)) + ' tracked file(s) modified' if dirty else 'clean'} |
| Packaged | {date.today().isoformat()} |
| Version string | `{full}` -- read back out of every image, not assumed |

{knob_note}

## Presets

{chr(10).join(sections)}
## Files

| Binary | Preset | MD5 (first 12) | Bytes |
|---|---|---|---|
{file_lines}

## Verified

_Nothing is recorded here by the script. List what was actually run on hardware, with the date and the
boards, before this package is handed over._
"""
    (out_dir / "MANIFEST.md").write_text(manifest, encoding="utf-8")
    print(f"\npackage: {out_dir}")


if __name__ == "__main__":
    main()
