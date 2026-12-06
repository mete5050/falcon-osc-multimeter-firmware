// Falcon fork, iş listesi §9: the HOLD/SAVE long press's data files (see falcon_save.hpp).
#include "openosc/application/falcon_save.hpp"
#include "openosc/storage/open_file.hpp"
#include <cmath>
#include <cstdio>
#include <cstring>

#ifndef OPENOSC_VERSION
#define OPENOSC_VERSION "dev"
#endif

namespace openosc::falcon {
namespace {
bool put(OpenFile &file, const char *text, size_t bytes) {
    UINT written = 0;
    return f_write(&file.file(), text, UINT(bytes), &written) == FR_OK && written == bytes;
}
const char *unitOf(Quantity q) {
    switch (q) {
    case Quantity::Voltage: return "V";
    case Quantity::Current: return "A";
    case Quantity::Resistance: return "Ohm";
    case Quantity::Capacitance: return "F";
    case Quantity::Frequency: return "Hz";
    case Quantity::Temperature: return "degC";
    default: return "";
    }
}
} // namespace

[[gnu::noinline]] bool writeCaptureSidecar(const char *capturePath, const ScopeRequest &request,
                                           const uint32_t (&millivoltsPerDivision)[2], uint32_t uptimeMs) {
    if (!capturePath || !*capturePath) return false;
    char path[96];
    const char *slash = std::strrchr(capturePath, '/');
    const char *dot = std::strchr(slash ? slash : capturePath, '.');
    const size_t stem = dot ? size_t(dot - capturePath) : std::strlen(capturePath);
    if (stem + 6 > sizeof path) return false;
    std::memcpy(path, capturePath, stem);
    std::memcpy(path + stem, ".JSON", 6);

    char text[900];
    const auto &t = request.trigger;
    const auto &f = request.frontend;
    int n = std::snprintf(text, sizeof text,
        "{\n  \"format\": \"openosc-raw-gz\",\n  \"capture\": \"%s\",\n  \"firmware\": \"%s\",\n  \"uptime_ms\": %lu,\n"
        "  \"timebase_ns\": %llu,\n  \"time_per_div_s\": %.9g,\n  \"record_points\": %lu,\n  \"roll\": %s,\n"
        "  \"trigger\": {\"channel\": %u, \"edge\": \"%s\", \"mode\": \"%s\", \"level_code\": %d, \"position_permille\": %u},\n"
        "  \"channels\": [\n",
        slash ? slash + 1 : capturePath, OPENOSC_VERSION, (unsigned long)uptimeMs,
        (unsigned long long)request.timebaseNs, double(request.timebaseNs) * 1e-9, (unsigned long)request.recordPoints,
        request.rolling() ? "true" : "false", unsigned(t.channel) + 1, t.edge == scope::Edge::Rising ? "rising" : "falling",
        t.mode == scope::TriggerMode::Auto ? "auto" : t.mode == scope::TriggerMode::Normal ? "normal" : "single",
        int(t.level), unsigned(t.position));
    for (unsigned c = 0; c < 2 && n > 0 && size_t(n) < sizeof text; ++c) {
        n += std::snprintf(text + n, sizeof text - size_t(n),
            "    {\"channel\": %u, \"enabled\": %s, \"volts_per_div\": %.6g, \"coupling\": \"%s\", \"position\": %d, "
            "\"probe\": %.6g}%s\n",
            c + 1, f.enabled[c] ? "true" : "false", millivoltsPerDivision[c] * 1e-3,
            f.coupling[c] == scope::Coupling::Dc ? "dc" : "ac", f.position[c],
            double(request.probeNumerator[c]) / double(request.probeDenominator[c] ? request.probeDenominator[c] : 1),
            c ? "" : ",");
    }
    if (n <= 0 || size_t(n) + 4 >= sizeof text) return false;
    n += std::snprintf(text + n, sizeof text - size_t(n), "  ]\n}\n");

    OpenFile file;
    if (!file.open(path, FA_CREATE_ALWAYS | FA_WRITE)) return false;
    const bool ok = put(file, text, size_t(n));
    return file.close() && ok;
}

[[gnu::noinline]] bool writeMeterTrend(const dmm::History &history, uint64_t nowUs, Quantity quantity, char *path, size_t capacity) {
    if (history.empty() || capacity < 32) return false;
    f_mkdir("/openosc/LOGS"); // Usually there already (FR_EXIST).
    FILINFO info;
    unsigned index = 1;
    for (; index < 100000; ++index) {
        std::snprintf(path, capacity, "/openosc/LOGS/TRD%05u.CSV", index);
        if (f_stat(path, &info) == FR_NO_FILE) break;
    }
    if (index == 100000) return false;
    OpenFile file;
    if (!file.open(path, FA_CREATE_NEW | FA_WRITE)) return false;
    char line[112];
    const double span = double(history.spanUs()) * 1e-6, step = span / dmm::History::Columns;
    int n = std::snprintf(line, sizeof line, "# Falcon DMM trend, %s, span %g s, firmware %s\n", unitOf(quantity), span, OPENOSC_VERSION);
    bool ok = n > 0 && put(file, line, size_t(n));
    n = std::snprintf(line, sizeof line, "seconds,minimum,maximum,overload\n");
    ok = ok && put(file, line, size_t(n));
    for (unsigned c = 0; ok && c < dmm::History::Columns; ++c) {
        dmm::History::Column column;
        if (!history.column(c, nowUs, column)) continue; // No reading in it.
        const double seconds = -span + (c + 1) * step;
        if (column.empty()) n = std::snprintf(line, sizeof line, "%.3f,,,%u\n", seconds, unsigned(column.overload));
        else n = std::snprintf(line, sizeof line, "%.3f,%.7g,%.7g,%u\n", seconds, double(column.minimum), double(column.maximum),
                               unsigned(column.overload));
        ok = n > 0 && put(file, line, size_t(n));
    }
    return file.close() && ok;
}
} // namespace openosc::falcon
