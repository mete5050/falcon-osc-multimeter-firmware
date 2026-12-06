#!/usr/bin/env python3
"""Falcon ATE: run a YAML test plan on the ZT703S multimeter over USB SCPI (iş listesi §6).

Each step: ask the operator to connect the probes (extra warning for igniter / LiPo steps), configure
the DMM, take N readings, judge mean against the step's window (or a firmware preset), write one CSV
row. The device shows the step on its PC card (SYST:DISP:REM:TEXT) and its own PASS/FAIL pill
(DMM:LIM:*). The panel must be closed: it would hold the same COM port.

    python3 tools/falcon_ate.py tests/eval_board_rails.yaml
    python3 tools/falcon_ate.py tests/eval_board_rails.yaml --port COM14 --out results/ --serial EB-007
    python3 tools/falcon_ate.py tests/eval_board_rails.yaml --dry-run      # no device: check the plan

Plan format (see tests/eval_board_rails.yaml):
    name: ...                 # plan name, goes to the CSV and report
    samples: 10               # default readings per step
    steps:
      - name: 3V3 rail
        function: VOLT:DC     # DMM:CONF:<function>  (VOLT:DC, VOLT:AC, RES, CONT, DIOD, CAP, CURR:DC, MVOL:DC ...)
        preset: RAY 3V3       # a firmware preset (DMM:LIM:PRES), or:
        low: 3.135            # window, either side may be left out
        high: 3.465
        samples: 20
        settle: 1.0           # seconds to wait after configuring
        prompt: "Siyah prob GND, kırmızı TP3"
        warning: "..."        # extra confirmation (igniter, LiPo)
        kind: igniter | lipo  # adds the standard safety warning
"""
import argparse
import csv
import datetime as dt
import math
import statistics
import sys
import time
from pathlib import Path

import yaml

ROOT = Path(__file__).resolve().parents[1]
VID, PID = 0x0483, 0x572A
OVERLOAD = 9.0e37
SAFETY = {
    "igniter": "ATEŞLEYİCİ: bataryalar ve ateşleme hattı SÖKÜLÜ mü? Ölçüm akımı düşük ama kural kural.",
    "lipo": "LiPo: şişme/hasar yok mu, problar kısa devre yapmayacak şekilde mi? Yanında yangın kumu/çantası var mı?",
}


class DryDevice:
    """Stands in for the meter in --dry-run: answers every query plausibly."""

    def __init__(self):
        self.low = self.high = None

    def write(self, cmd):
        print(f"  > {cmd}")

    def query(self, cmd, timeout=None):
        print(f"  ? {cmd}")
        if cmd.startswith("*IDN"):
            return "OpenOSC,ZT703S,DRYRUN,0.23.18-falcon"
        if cmd.startswith("SYST:ERR"):
            return '0,"No error"'
        if cmd.startswith("DMM:READ"):
            lo = self.low if self.low is not None else 0.0
            hi = self.high if self.high is not None else lo * 2 + 1
            return f"{(lo + hi) / 2:.6g}"
        if cmd.startswith("DMM:LIM:RES"):
            return "PASS"
        return "0"

    def close(self):
        pass


class Device:
    def __init__(self, port):
        import serial
        self.port = serial.Serial(port, timeout=5, write_timeout=5)
        self.port.reset_input_buffer()

    def write(self, cmd):
        self.port.write(cmd.encode("ascii", "replace") + b"\n")

    def query(self, cmd, timeout=5):
        self.port.timeout = timeout
        self.write(cmd)
        reply = self.port.readline()
        if not reply.endswith(b"\n"):
            raise RuntimeError(f"no reply to {cmd}")
        return reply.decode("ascii", "replace").strip()

    def check(self, what):
        err = self.query("SYST:ERR?")
        if not err.startswith("0,"):
            raise RuntimeError(f"{what}: {err}")

    def close(self):
        self.port.close()


def find_port():
    from serial.tools import list_ports
    ports = [p.device for p in list_ports.comports() if p.vid == VID and p.pid == PID]
    if len(ports) != 1:
        raise SystemExit(f"OpenOSC portu bulunamadı ya da birden çok ({ports}): --port ver")
    return ports[0]


def ascii_text(text):
    """The device fonts have no Turkish letters."""
    table = str.maketrans("çğıöşüÇĞİÖŞÜ", "cgiosuCGIOSU")
    return text.translate(table).encode("ascii", "replace").decode()[:44]


def ask(question, assume_yes):
    if assume_yes:
        print(f"{question} [e] (otomatik)")
        return True
    while True:
        answer = input(f"{question} [e/h/a(tla)] ").strip().lower()
        if answer in ("e", "evet", "y", "yes", ""):
            return True
        if answer in ("h", "hayir", "hayır", "n", "no"):
            raise SystemExit("Operatör durdurdu.")
        if answer in ("a", "atla", "s", "skip"):
            return False


def number(text):
    try:
        v = float(text)
    except ValueError:
        return math.nan
    return math.inf if abs(v) >= OVERLOAD else v


def judge(value, low, high):
    if math.isnan(value):
        return "NONE"
    if low is not None and value < low:
        return "FAIL"
    if high is not None and value > high:
        return "FAIL"
    return "PASS"


def load_plan(path):
    plan = yaml.safe_load(Path(path).read_text(encoding="utf-8"))
    if not isinstance(plan, dict) or not plan.get("steps"):
        raise SystemExit(f"{path}: 'steps' listesi yok")
    for i, step in enumerate(plan["steps"], 1):
        if "name" not in step or "function" not in step:
            raise SystemExit(f"{path}: adım {i}: 'name' ve 'function' gerekli")
        if "preset" not in step and step.get("low") is None and step.get("high") is None:
            raise SystemExit(f"{path}: adım {i} ({step['name']}): 'preset' ya da 'low'/'high' gerekli")
        if step.get("kind") not in (None, "igniter", "lipo"):
            raise SystemExit(f"{path}: adım {i}: kind igniter ya da lipo olmalı")
    return plan


def run_step(dev, step, default_samples, assume_yes, dry):
    name = step["name"]
    print(f"\n== {name}")
    dev.write(f'SYST:DISP:REM:TEXT "{ascii_text(name)}"')
    for warning in filter(None, [SAFETY.get(step.get("kind")), step.get("warning")]):
        print(f"!! {warning}")
        ask("Güvenlik kontrolü tamam mı?", assume_yes)
    if step.get("prompt"):
        print(f"   {step['prompt']}")
    if not ask("Problar bağlandı mı?", assume_yes):
        return {"result": "SKIP"}
    dev.write("*CLS")
    dev.write(f"DMM:CONF:{step['function']}")
    low, high = step.get("low"), step.get("high")
    if "preset" in step:
        dev.write(f'DMM:LIM:PRES "{step["preset"]}"')
        if not dry:
            dev.check(f"preset {step['preset']}")
            low_s, high_s = dev.query("DMM:LIM:LOW?"), dev.query("DMM:LIM:HIGH?")
            low = None if low_s.upper().startswith("NONE") or math.isnan(number(low_s)) else number(low_s)
            high = None if high_s.upper().startswith("NONE") or math.isnan(number(high_s)) else number(high_s)
    else:
        # The firmware refuses low > high at every step: open the top first, then set low, then high.
        dev.write("DMM:LIM:HIGH 1E30")
        dev.write(f"DMM:LIM:LOW {'NONE' if low is None else low}")
        dev.write(f"DMM:LIM:HIGH {'NONE' if high is None else high}")
        dev.write("DMM:LIM:STAT ON")
    if dry:
        dev.low, dev.high = low, high
    else:
        dev.check(f"configure {step['function']}")
    time.sleep(float(step.get("settle", 1.0)) if not dry else 0)
    samples = int(step.get("samples", default_samples))
    readings = []
    for _ in range(samples):
        readings.append(number(dev.query("DMM:READ?", timeout=10)))
        if not dry:
            time.sleep(0.25)
    finite = [r for r in readings if math.isfinite(r)]
    over = sum(1 for r in readings if math.isinf(r))
    if over and not finite:
        mean = math.inf
        sd = 0.0
    else:
        mean = statistics.fmean(finite) if finite else math.nan
        sd = statistics.stdev(finite) if len(finite) > 1 else 0.0
    result = judge(mean, low, high)
    device = dev.query("DMM:LIM:RES?")
    print(f"   ortalama {mean:.6g}  σ {sd:.3g}  n={len(readings)} OL={over}  sınır [{low} .. {high}]  → {result} (cihaz {device})")
    return {"result": result, "mean": mean, "stdev": sd, "n": len(readings), "overload": over,
            "low": low, "high": high, "device_verdict": device,
            "min": min(finite) if finite else math.nan, "max": max(finite) if finite else math.nan}


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("plan", type=Path)
    ap.add_argument("--port")
    ap.add_argument("--out", type=Path, default=Path("results"))
    ap.add_argument("--serial", default="", help="board serial / label for the CSV")
    ap.add_argument("--operator", default="")
    ap.add_argument("--dry-run", action="store_true", help="no device: walk the plan with simulated readings")
    ap.add_argument("--yes", action="store_true", help="answer every operator prompt yes (bench automation)")
    args = ap.parse_args()

    plan = load_plan(args.plan)
    dev = DryDevice() if args.dry_run else Device(args.port or find_port())
    started = dt.datetime.now()
    rows = []
    try:
        idn = dev.query("*IDN?")
        if not idn.startswith("OpenOSC"):
            raise SystemExit(f"OpenOSC değil: {idn}")
        print(f"Cihaz: {idn}\nPlan: {plan.get('name', args.plan.stem)} ({len(plan['steps'])} adım)")
        dev.write("SYST:PAR ON")          # one session, DMM: commands whatever the screen
        dev.write("SYST:DISP:REM ON")     # PC card on the device (Falcon §5.4)
        for step in plan["steps"]:
            dev.write("SYST:DISP:REM ON")  # heartbeat: the card drops after 5 s of silence
            r = run_step(dev, step, int(plan.get("samples", 10)), args.yes, args.dry_run)
            rows.append({"step": step["name"], "function": step["function"], "preset": step.get("preset", ""), **r})
    except KeyboardInterrupt:
        print("\nDurduruldu.")
    finally:
        try:
            dev.write("DMM:LIM:STAT OFF")
            dev.write("SYST:DISP:REM OFF")
        except Exception:  # noqa: BLE001 - the port may be gone
            pass
        dev.close()

    args.out.mkdir(parents=True, exist_ok=True)
    stamp = started.strftime("%Y%m%d-%H%M%S")
    path = args.out / f"{args.plan.stem}-{args.serial or 'board'}-{stamp}.csv"
    fields = ["timestamp", "plan", "serial", "operator", "step", "function", "preset", "low", "high",
              "mean", "stdev", "min", "max", "n", "overload", "result", "device_verdict"]
    with path.open("w", newline="", encoding="utf-8") as f:
        w = csv.DictWriter(f, fieldnames=fields, extrasaction="ignore")
        w.writeheader()
        for r in rows:
            w.writerow({"timestamp": started.isoformat(timespec="seconds"), "plan": plan.get("name", args.plan.stem),
                        "serial": args.serial, "operator": args.operator, **r})
    passed = sum(r["result"] == "PASS" for r in rows)
    failed = [r["step"] for r in rows if r["result"] == "FAIL"]
    skipped = [r["step"] for r in rows if r["result"] == "SKIP"]
    print(f"\nÖzet: {passed}/{len(rows)} PASS" + (f", FAIL: {', '.join(failed)}" if failed else "")
          + (f", atlanan: {', '.join(skipped)}" if skipped else ""))
    print(f"CSV: {path}")
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
