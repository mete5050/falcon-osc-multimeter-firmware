# Falcon OSC: multimeter firmware

**A fork of [OpenOSC](https://github.com/bve/OpenOSC) for the ZT703S handheld oscilloscope-multimeter.**
It is based on OpenOSC 0.23.20 and adds the changes below. Current version: `0.23.20-falcon.16`.

| Oscilloscope | Multimeter | Signal generator |
|---|---|---|
| ![Scope](scope.png) | ![Multimeter](dmm-temperature.png) | ![Generator](generator.png) |
| ![Scope Analyze](scope-analyze.png) | ![DMM HOLD](dmm-hold.png) | ![Generator menu](generator-menu.png) |
| ![Scope menu](scope-menu.png) | ![DMM menu](dmm-menu.png) | |

## What Falcon adds
- **Falcon look:** dark theme, Falcon logo at boot and in the top bars, CH1 red, CH2 white.
- **Scope DVM:** large readouts in the channel colours (DC mean, RMS or AC RMS).
  Turn it on with `SYST:FALC:SET "display.dvm","dc"` (`off`, `dc`, `rms` or `ac`).
- **PC mode:** while Falcon Panel drives the meter, the screen shows a still "CONNECTED TO PC" card.
  This screen draws far less power than the full interface.
- **Standby:** choose the 10 min backlight timeout and the screen dims to a still "STANDBY" card.
  Auto power-off can be set to 15, 30, 45 or 60 min.
- **Voltage warning beep:** a long beep when the DMM voltage warning starts. It needs the Wireless Module, which has the buzzer.
- **Lite profile** (`display.profile`): turns off glow, persistence and density shading, for a faster screen.
- **Storage check:** `SYST:FALC:STOR?` reports the state of the internal disk.
- **Other additions:** DMM limit presets, a battery charge offset, and the HOLD/SAVE long-press action.
- **Tools:** `tools/falcon_flash.py` (USB update) and `tools/falcon_ate.py` (test runs from YAML files).

## Install
1. Hold the key that starts **Recovery**, then choose UPDATE FIRMWARE. The meter shows up as a USB disk.
2. Delete any old `.OSC` file in `openosc/UPDATE/` and copy the new one there.
3. Pick the file in the list and confirm with **MENU**.

Recovery and the factory calibration area are not changed. The ZOYI logo at power-on comes from Recovery.
Use it at your own risk, as with OpenOSC. Licence: GPL-3.0, same as OpenOSC. All credit for the base firmware goes to the OpenOSC authors.

