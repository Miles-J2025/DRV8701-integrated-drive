"""Build actual car UI/panel sources with test-only HAL/services; output PBM frames."""
from pathlib import Path
import argparse
import subprocess
import os

root = Path(__file__).resolve().parents[2]
host = Path(__file__).resolve().parent / "host"
vehicle = root / "车载电驱_v1.6.0_Keil5"
parser = argparse.ArgumentParser()
parser.add_argument("--out", type=Path, required=True)
args = parser.parse_args()
out = args.out.resolve()
(out / "frames").mkdir(parents=True, exist_ok=True)
common = [os.environ.get("CC", "gcc"), "-std=c99", "-Wall", "-Wextra", "-Werror",
          "-pedantic", "-fsanitize=address,undefined", "-g"]
for include in (host, vehicle / "App/Inc", vehicle / "Config/Inc", vehicle / "Devices/Inc", vehicle / "BSP/Inc"):
    common += ["-I", str(include)]
for name, sources in (
    ("render_test", ["App/Src/ui.c", "Devices/Src/ssd1306.c"]),
    ("panel_test", ["App/Src/panel.c"]),
):
    exe = out / name
    subprocess.run(common + [str(vehicle / p) for p in sources] + [str(host / (name + ".c")), "-o", str(exe)], check=True)
    result = subprocess.run([str(exe)], cwd=out, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    (out / (name + ".log")).write_text(result.stdout, encoding="utf-8")
    print(result.stdout, end="")
    result.check_returncode()
