"""Independent v1.6 baseline host check and v1.7 static audit; Python 3 + cc.
Use --baseline only on the frozen source, --audit on the integrated checkout.
No production source is edited; temporary output is deleted.
"""
import argparse
import hashlib
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
C = ROOT / "车载电驱_v1.6.0_Keil5"
H = ROOT / "Handheld_F103" / "工程"
HERE = Path(__file__).resolve().parent
BASE = "7237b98406807b086c062ca450d7bf75fdbc9290"

def blob(path):
    data = path.read_bytes()
    return hashlib.sha1(b"blob " + str(len(data)).encode() + b"\0" + data).hexdigest()

def baseline():
    car = C / "Services/Src/vehicle_control.c"
    rocker = H / "Core/Src/Rocker.c"
    for p, expected in [(car, "61189a99150917474fc675c01918aaf3db6fb463"),
                        (rocker, "7a41443bcdd2793e09acdfa557edab4cde8c7f68")]:
        if blob(p) != expected:
            raise SystemExit("BLOCKED: not frozen baseline source: " + str(p))
    with tempfile.TemporaryDirectory(prefix="drv8701-d-") as tmp:
        t = Path(tmp)
        (t / "stm32f1xx_hal.h").write_text(
            "#include <stdint.h>\ntypedef int HAL_StatusTypeDef;\nuint32_t HAL_GetTick(void);\n")
        (t / "adc.h").write_text(
            "#include <stdint.h>\ntypedef struct { int unused; } ADC_HandleTypeDef;\n"
            "extern ADC_HandleTypeDef hadc1;\n#define HAL_OK 0\n"
            "int HAL_ADCEx_Calibration_Start(ADC_HandleTypeDef *);\n"
            "int HAL_ADC_Start_DMA(ADC_HandleTypeDef *,uint32_t *,uint32_t);\n"
            "int HAL_ADC_Stop_DMA(ADC_HandleTypeDef *);\n")
        exe = t / ("baseline.exe" if os.name == "nt" else "baseline")
        cmd = [os.environ.get("CC", "cc"), "-std=c99", "-Wall", "-Wextra", "-Werror"]
        for d in (t, C/"Services/Inc", C/"Config/Inc", C/"BSP/Inc", H/"Core/Inc"):
            cmd += ["-I", str(d)]
        cmd += [str(car), str(rocker), str(HERE/"baseline.c"), "-o", str(exe)]
        subprocess.run(cmd, check=True)
        subprocess.run([str(exe)], check=True)

def without_comments(s):
    # Preserve string literals (CLI and protocol are intentionally scanned).
    return re.sub(r'("(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\')|/\*[\s\S]*?\*/|//[^\n]*',
                  lambda m: m.group(1) or "", s)

def audit(root=C, handset=H):
    problems = []
    # UI must not own motor or data mutations. Low-level outputs limited to
    # control/safety/BSP; unknown new callers fail closed for human review.
    mutation = re.compile(r"\b(?:MotorControl_(?:Run|Stop|StopAll|StopAllImmediate|Toggle|Reverse|SetDuty|CommandSigned|SetSpeed|SetSafetyInhibit|SetFaultMask)|BspMotor_(?:SetOutput|Stop|StopAll|EmergencyStop)|V17_Data(?:Apply|Save)|HAL_FLASH(?:Ex)?_\w+|__HAL_TIM_SET_COMPARE)\s*\(")
    low = re.compile(r"\b(?:BspMotor_SetOutput|__HAL_TIM_SET_COMPARE|HAL_TIM_PWM_Start)\s*\(|->CCR[1-4]\s*=")
    for p in sorted(root.rglob("*.c")):
        rel = p.relative_to(root).as_posix()
        if not rel.startswith(("App/", "Services/", "BSP/", "Devices/", "Core/")):
            continue
        s = without_comments(p.read_text(encoding="utf-8-sig", errors="replace"))
        if rel.startswith(("App/Src/panel", "App/Src/ui", "Devices/Src/ssd1306")) and mutation.search(s):
            problems.append("UI mutation: " + rel)
        if low.search(s) and rel not in ("BSP/Src/bsp_motor.c", "Services/Src/motor_control.c",
                                         "Services/Src/vehicle_control.c"):
            if not (rel.startswith("Services/Src/safety") or rel.startswith("Services/Src/wheel_calibration")):
                problems.append("review direct PWM call: " + rel)
        if rel.startswith("App/") and re.search(r"\bBspEncoder_(?:Read|TakeDelta)\s*\(", s):
            problems.append("UI consumes encoder delta: " + rel)
    comm = without_comments((root/"Services/Src/communication.c").read_text(encoding="utf-8-sig"))
    if re.search(r"M1\|M2\s+RUN|\"DRIVE \"", comm):
        problems.append("legacy CLI motion dispatch/help present: inspect compile guards and production build")
    def macros(p):
        return dict(re.findall(r"^#define\s+(CAR_TELEM_\w+)\s+([^/\r\n]+)", p.read_text(encoding="utf-8-sig"), re.M))
    a,b = macros(root/"Config/Inc/car_telemetry.h"),macros(handset/"Config/Inc/car_telemetry.h")
    for key in ("ADDRESS","VOLTAGE","CURRENT","WHEELS","FAULT","STALE_MS"):
        k = "CAR_TELEM_" + key
        if k not in a or k not in b or a[k].strip() != b[k].strip():
            problems.append("protocol mismatch: " + k)
    print("STATIC ONLY: common D0-D3 and address/staleness checked; not a wire transaction")
    for p in problems:
        print("FINDING:", p)
    print("static findings:", len(problems))
    return int(bool(problems))

def selftest():
    # Negative control: injected forbidden call and mismatching field must
    # produce findings. No production source is changed.
    with tempfile.TemporaryDirectory() as tmp:
        c,h = Path(tmp)/"c",Path(tmp)/"h"
        for p in (c/"App/Src",c/"Services/Src",c/"Config/Inc",h/"Config/Inc"):
            p.mkdir(parents=True)
        (c/"App/Src/ui.c").write_text("void x(void){ MotorControl_Run(0); }\n")
        (c/"Services/Src/communication.c").write_text('char *x="DRIVE ";\n')
        header = "\n".join("#define CAR_TELEM_"+x+" "+str(i) for i,x in enumerate(("ADDRESS","VOLTAGE","CURRENT","WHEELS","FAULT","STALE_MS")))
        (c/"Config/Inc/car_telemetry.h").write_text(header)
        (h/"Config/Inc/car_telemetry.h").write_text(header.replace("FAULT 4","FAULT 9"))
        if audit(c,h) != 1:
            raise AssertionError("negative control was not detected")
        (c/"App/Src/ui.c").write_text("void x(void){}\n")
        (c/"Services/Src/communication.c").write_text("void x(void){}\n")
        (h/"Config/Inc/car_telemetry.h").write_text(header)
        if audit(c,h) != 0:
            raise AssertionError("clean control falsely failed")
    print("static scanner negative/clean controls PASS")

if __name__ == "__main__":
    p=argparse.ArgumentParser()
    p.add_argument("mode", choices=("baseline","audit","selftest"))
    a=p.parse_args()
    if a.mode=="baseline":
        baseline()
    elif a.mode=="audit":
        sys.exit(audit())
    else:
        selftest()
