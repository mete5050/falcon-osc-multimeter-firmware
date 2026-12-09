#pragma once
#include "openosc/settings/preferences.hpp"
#include <cstdint>

// Falcon fork: PC mode (iş listesi §5.4, §11.2). While a computer drives the meter (Falcon Panel, ATE) the
// screen stops: LVGL does not refresh at all, and a still card is drawn straight into the shown
// framebuffer (falcon_pc_screen.hpp), or the backlight goes off (display.pc_mode "off"). Only the
// reading line is redrawn, at display.pc_refresh (0.5 Hz default, 1, 2 Hz, or never). The DMM voltage
// warning always shows through (LVGL takes the screen back, backlight on).
// It ends after TimeoutMs without SYST:DISP:REM ON (the host's heartbeat, every 2 s) or on
// SYST:DISP:REM OFF. A key also ends it, and that lasts: `dismissed` holds the meter for the user
// until the host sends OFF or its heartbeat times out (SYST:DISP:REM? 2).
namespace openosc::falcon {
struct PcMode {
    static constexpr uint32_t TimeoutMs = 5000;
    bool requested = false;
    bool dismissed = false; // A key ended it: ON heartbeats keep it ended.
    uint8_t screen = 0, refresh = 0; // display.pc_mode, display.pc_refresh (preferences.hpp): in this padding, ITCM is full.
    uint32_t beat = 0;      // The last SYST:DISP:REM ON (the engine's clock: Board::milliseconds()).
    char text[46] = "";     // SYST:DISP:REM:TEXT, e.g. "TEST SURUYOR - ADIM 3/12".
    uint8_t profile = 0;    // display.profile (0 full, 1 lite, §11.5): the byte text gave up, ITCM is full.
    uint8_t dvm = 0;        // display.dvm (scope big readout: 0 off, 1 dc, 2 rms, 3 ac): text gave up another byte.
    bool alive(uint32_t now) const { return requested && uint32_t(now - beat) < TimeoutMs; }
    bool active(uint32_t now) const { return alive(now) && !dismissed; }
    unsigned state(uint32_t now) const { return dismissed && alive(now) ? 2 : active(now) ? 1 : 0; } // SYST:DISP:REM?
    void on(uint32_t now) { requested = true; beat = now; }
    void off() { requested = dismissed = false; text[0] = 0; }
};
// ITCM (.dmm_log, zeroed at reset), not DTCM: the application stack shares DTCM.
PcMode &pcMode(); // controller.cpp

// display.pc_mode / display.pc_refresh live with the other Falcon settings (preferences.hpp).
enum class PcScreen : uint8_t { Logo, Off };
inline constexpr uint32_t PcRefreshMs[] = {2000, 1000, 500, 0}; // 0: drawn once.
} // namespace openosc::falcon
