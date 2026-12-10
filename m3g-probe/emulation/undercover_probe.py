"""Boot Undercover using an isolated Azahar SD card and check the GPU log."""
import argparse
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("app", type=Path)
parser.add_argument("jar", type=Path)
parser.add_argument("output", type=Path, help="new directory for logs and screenshots")
parser.add_argument("--frames", type=int, default=10500)
parser.add_argument("--resolution", help="saved per-game canvas size, e.g. 176x208")
args = parser.parse_args()
args.output.mkdir(parents=True)
sd = args.output / "userdata/Azahar/sdmc/3ds/NanoJavaM3G"
games = sd / "Games"
games.mkdir(parents=True)
shutil.copyfile(args.jar, games / args.jar.name)
if args.resolution:
    size = re.fullmatch(r"[1-9][0-9]*x[1-9][0-9]*", args.resolution)
    if not size:
        parser.error("--resolution must be WIDTHxHEIGHT")
    file_id = 2166136261
    for byte in os.fsencode(args.jar.name).lower():
        file_id = ((file_id ^ byte) * 16777619) & 0xffffffff
    config = sd / "Config"
    config.mkdir()
    (config / f"display-{file_id:08x}.cfg").write_text(args.resolution + "\n")
env = os.environ.copy()
env["NJ_OUTPUT_DIR"] = str(args.output.resolve())
# Open Config with Y, enable GPU Mode with Y, then save and launch with A.
# Start sends the default J2ME left softkey.
env.setdefault("NJ_BUTTONS", ",".join(["60:1", "85:1", "110:8", "155:8"] +
    [f"{frame}:3" for frame in range(350, args.frames - 100, 200)]))
with (args.output / "azahar.log").open("w") as log:
    subprocess.run([sys.executable, str(Path(__file__).with_name("run.py")),
                    str(args.app.resolve()), str(args.frames)],
                   stdout=log, stderr=subprocess.STDOUT, env=env, check=True, timeout=240)

probe = (sd / "probe.log").read_text()
if args.resolution and f"M3G GPU canvas: {args.resolution}" not in probe:
    raise SystemExit("GPU did not bind the requested canvas size.")
passes = re.findall(r"M3G GPU passes=(\d+).*?omitted=(\d+)", probe)
if ("omit unsupported blends" not in probe or not passes or
        int(passes[-1][0]) < 45 or int(passes[-1][1]) == 0 or
        "M3G queue slices/ms:" not in probe):
    raise SystemExit("Probe did not reach the expected GPU tutorial workload. Inspect probe.log.")
print(f"GPU tutorial workload verified ({passes[-1][0]} passes, {passes[-1][1]} omitted draws).")
