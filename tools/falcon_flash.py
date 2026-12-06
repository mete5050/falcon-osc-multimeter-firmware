#!/usr/bin/env python3
"""Falcon: key-free USB firmware update for the ZT703S (build -> upload -> install -> *IDN? check).

Wraps scripts/scpi_flash.py (MMEM:UPL:DATA / MMEM:UPL:END? / SYST:REC:INST). Never touches the
factory block or Recovery: Recovery itself installs the staged image after its usual checks.

    python3 tools/falcon_flash.py                      # newest build/falcon-v1/firmware .OSC, port auto
    python3 tools/falcon_flash.py path/to/FW.OSC --port COM14
    python3 tools/falcon_flash.py --build              # pio run -e firmware first
"""
import argparse
import os
import shutil
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "scripts"))

import serial  # noqa: E402
from serial.tools import list_ports  # noqa: E402

import scpi_flash  # noqa: E402

VID, PID = 0x0483, 0x572A
BUILD_DIR = ROOT / "build" / "falcon-v1"
MIN_PERCENT = 30  # Below this, refuse unless external power is present.


def find_port():
    ports = [p for p in list_ports.comports() if p.vid == VID and p.pid == PID]
    if not ports:
        raise ValueError("no OpenOSC CDC port (USB 0483:572A) found: is USB enabled and the 200/100 profile active?")
    if len(ports) > 1:
        raise ValueError("several OpenOSC ports found, choose one with --port: "
                         + ", ".join(p.device for p in ports))
    return ports[0].device


def build():
    pio = shutil.which("pio") or str(Path(sys.executable).parent / "Scripts" / "pio.exe")
    env = dict(os.environ, PLATFORMIO_BUILD_DIR=str(BUILD_DIR), OPENOSC_RELEASE_LANGUAGE="en")
    subprocess.run([pio, "run", "-e", "firmware"], cwd=ROOT, env=env, check=True)


def newest_image():
    images = sorted(BUILD_DIR.glob("firmware/*.OSC"), key=lambda p: p.stat().st_mtime)
    if not images:
        raise ValueError(f"no .OSC under {BUILD_DIR / 'firmware'}: run with --build")
    return images[-1]


def power_check(device, force):
    """SYST:BATT? (Falcon firmware): millivolts,percent,external,full,measured. Older firmware: NAN, skipped."""
    with serial.Serial(device, timeout=5, write_timeout=5) as port:
        port.reset_input_buffer()
        reply = scpi_flash.query(port, "SYST:BATT?")
    fields = reply.split(",")
    if len(fields) < 4:
        print(f"Battery state unknown ({reply!r}), continuing.")
        return
    percent, external = int(float(fields[1])), fields[2] == "1"
    print(f"Battery {fields[0]} mV, {percent} %, {'charging' if external else 'on battery'}")
    if percent < MIN_PERCENT and not external and not force:
        raise ValueError(f"battery {percent} % and no charger: connect power or pass --force")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("image", nargs="?", type=Path, help=".OSC file (default: newest Falcon build)")
    parser.add_argument("--port", help="CDC port (default: find USB 0483:572A)")
    parser.add_argument("--build", action="store_true", help="build the firmware first")
    parser.add_argument("--force", action="store_true", help="skip the battery check")
    args = parser.parse_args()
    try:
        if args.build:
            build()
        image = args.image or newest_image()
        device = args.port or find_port()
        print(f"Image {image.name} -> {device}")
        power_check(device, args.force)
        # scpi_flash does preflight (SYST:REC:INST? = 1,1), upload, CRC receipt, install, *IDN? version check.
        started = time.monotonic()
        sys.argv = ["scpi_flash.py", device, str(image)]
        scpi_flash.main()
        print(f"Done in {time.monotonic() - started:.0f} s.")
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        parser.exit(1, f"falcon_flash: {error}\nIf the device stays in Recovery: UPDATE FIRMWARE -> file -> F3.\n")


if __name__ == "__main__":
    main()
