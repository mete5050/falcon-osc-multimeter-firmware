#pragma once
#include "openosc/acquisition/request.hpp"
#include "openosc/measurement/dmm/result.hpp"
#include "openosc/measurement/dmm/session.hpp"
#include <cstddef>
#include <cstdint>

// Falcon fork, iş listesi §9: what the HOLD/SAVE long press keeps (display.hold_save, falcon::holdSave
// in preferences.hpp): the data (default), the screen image, or both.
// Scope data: the existing RAW.GZ capture (Analyze -> SAVERAW) plus a small JSON beside it with the
// settings it was taken with. DMM data: the live trend's columns (dmm::History) as a CSV in /openosc/LOGS.
namespace openosc::falcon {
enum class HoldSave : uint8_t { Data, Image, Both, Count };

// "/openosc/CAPTURES/CAP00012.RAW.GZ" -> "/openosc/CAPTURES/CAP00012.JSON" with the capture's settings.
bool writeCaptureSidecar(const char *capturePath, const ScopeRequest &request, const uint32_t (&millivoltsPerDivision)[2],
                         uint32_t uptimeMs);
// /openosc/LOGS/TRDnnnnn.CSV: one row per trend column (oldest first). `path` receives the name.
bool writeMeterTrend(const dmm::History &history, uint64_t nowUs, Quantity quantity, char *path, size_t capacity);
} // namespace openosc::falcon
