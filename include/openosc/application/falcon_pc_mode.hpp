#pragma once
#include <cstdint>

// Falcon fork: PC mode (iş listesi §5.4). While a computer drives the meter (Falcon Panel, ATE) the screen
// stops its full-rate drawing: a still "PC'ye bağlı" card over everything, with one line of the latest
// reading and the host's status text, redrawn twice a second. The DMM voltage warning always shows
// through. It ends after TimeoutMs without SYST:DISP:REM ON (the host's heartbeat, every 2 s), on
// SYST:DISP:REM OFF, or on any key (the key is taken by the exit).
namespace openosc::falcon {
struct PcMode {
    static constexpr uint32_t TimeoutMs = 5000, RedrawMs = 500;
    bool requested = false;
    uint32_t beat = 0;      // The last SYST:DISP:REM ON (the engine's clock: Board::milliseconds()).
    char text[48] = "";     // SYST:DISP:REM:TEXT, e.g. "TEST SURUYOR - ADIM 3/12".
    bool active(uint32_t now) const { return requested && uint32_t(now - beat) < TimeoutMs; }
};
// ITCM (.dmm_log, zeroed at reset), not DTCM: the application stack shares DTCM.
PcMode &pcMode(); // controller.cpp
} // namespace openosc::falcon
