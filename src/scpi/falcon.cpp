// Falcon fork §11.3: the settings kept outside Preferences (preferences.hpp, namespace falcon), for the
// panel's Settings tab beside SYSTem:SET:
//   SYSTem:FALCon:KEYS?               "display.hold_save","display.pc_mode",...
//   SYSTem:FALCon:OPTions? "key"      the choices ("data","image","both"), or the range of a number (-250,250)
//   SYSTem:FALCon:SET? "key"          the value as the file has it ("off", -210)
//   SYSTem:FALCon:SET "key",value     a choice by name (quoted) or a number; saved with the settings.
//   SYSTem:FALCon:TIME utc,minutes    the clock: UTC seconds and the time zone; TIME? "utc,minutes,lse,...".
#include "openosc/scpi/engine.hpp"
#include "openosc/settings/preferences.hpp"
#include "openosc/measurement/dmm/voltage_warning.hpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace openosc::scpi {
namespace {
struct Choice {
    const char *path;
    const char *const *names;
    unsigned count;
    uint8_t &(*value)();
};
uint8_t &holdSaveValue() { return falcon::holdSave; }
constexpr Choice Choices[] = {
    {"display.hold_save", falcon::HoldSaveKeys, 3, holdSaveValue},
    {"display.pc_mode", falcon::PcScreenKeys, falcon::PcScreenCount, falcon::pcScreen},
    {"display.pc_refresh", falcon::PcRefreshKeys, falcon::PcRefreshCount, falcon::pcRefresh},
    {"display.profile", falcon::ProfileKeys, falcon::ProfileCount, falcon::profile},
    {"display.dvm", falcon::DvmKeys, falcon::DvmCount, falcon::dvm},
};
constexpr const char *ChargeOffset = "power.battery_charge_offset_mv";
// Falcon: the DMM voltage warning thresholds (whole volts, dmm::VoltageWarning::MinVolts..MaxVolts).
constexpr const char *WarnDc = "multimeter.warning_dc_v", *WarnAc = "multimeter.warning_ac_v";
// A quoted key at p (moves past it and a following comma). False: not one.
bool key(const char *&p, char *out, size_t size) {
    while (*p == ' ') ++p;
    if (*p != '"' && *p != '\'') return false;
    const char quote = *p++;
    size_t n = 0;
    while (*p && *p != quote) { if (n + 1 >= size) return false; out[n++] = *p++; }
    if (*p != quote) return false;
    out[n] = 0;
    ++p;
    while (*p == ' ') ++p;
    if (*p == ',') ++p;
    while (*p == ' ') ++p;
    return true;
}
const Choice *choice(const char *path) {
    for (const auto &c : Choices) if (!std::strcmp(c.path, path)) return &c;
    return nullptr;
}
} // namespace

bool Engine::falconCommand(const Command &c) {
    const auto match = [&](const char *pattern) { return Header::matches(c.header, pattern); };
    if (match("SYSTem:FALCon:KEYS")) {
        if (!c.query) { error(-109); return true; }
        char text[224]; size_t used = 0;
        for (const auto &ch : Choices) used += size_t(std::snprintf(text + used, sizeof text - used, "\"%s\",", ch.path));
        std::snprintf(text + used, sizeof text - used, "\"%s\",\"%s\",\"%s\"", ChargeOffset, WarnDc, WarnAc);
        reply("%s", text);
        return true;
    }
    if (match("SYSTem:FALCon:STORage")) {
        char text[200];
        if (!c.query) { error(-109); return true; }
        if (!backend_.falconStorage(text, sizeof text)) { error(-200, true); return true; }
        reply("%s", text);
        return true;
    }
    if (match("SYSTem:FALCon:DVM")) {
        char text[160];
        if (!c.query || !backend_.falconDvm(text, sizeof text)) { error(-109, c.query); return true; }
        reply("%s", text);
        return true;
    }
    if (match("SYSTem:FALCon:TIME")) {
        char text[80];
        if (c.query) {
            if (!backend_.falconTime(text, sizeof text)) { error(-200, true); return true; }
            reply("%s", text);
            return true;
        }
        char *end = nullptr;
        const unsigned long utc = std::strtoul(c.argument, &end, 10);
        if (end == c.argument || *end != ',') { error(-109); return true; }
        const char *zone = end + 1;
        const long minutes = std::strtol(zone, &end, 10);
        while (*end == ' ') ++end;
        if (end == zone || *end) { error(-104); return true; }
        if (const int e = backend_.falconTime(uint32_t(utc), int(minutes))) error(int16_t(e));
        return true;
    }
    const bool options = match("SYSTem:FALCon:OPTions");
    if (!options && !match("SYSTem:FALCon:SET")) return false;
    const char *p = c.argument;
    char path[48];
    if (!key(p, path, sizeof path)) { error(-109, c.query); return true; }
    const Choice *ch = choice(path);
    const bool charge = !std::strcmp(path, ChargeOffset);
    const int warn = !std::strcmp(path, WarnDc) ? 1 : !std::strcmp(path, WarnAc) ? 2 : 0; // 0: not a threshold.
    if (!ch && !charge && !warn) { error(-224, c.query); return true; }
    if (options) {
        if (!c.query) { error(-109); return true; }
        if (charge) { reply("%d,%d", -250, 250); return true; }
        if (warn) { reply("%d,%d", int(dmm::VoltageWarning::MinVolts), int(dmm::VoltageWarning::MaxVolts)); return true; }
        char text[96]; size_t used = 0; text[0] = 0;
        for (unsigned i = 0; i < ch->count; ++i) used += size_t(std::snprintf(text + used, sizeof text - used, "%s\"%s\"", i ? "," : "", ch->names[i]));
        reply("%s", text);
        return true;
    }
    if (c.query) {
        if (*p) { error(-108, true); return true; }
        if (warn) reply("%d", backend_.voltageWarning(warn == 2));
        else if (charge) reply("%d", backend_.batteryChargeOffset());
        else reply("\"%s\"", ch->names[ch->value() % ch->count]);
        return true;
    }
    if (warn) {
        double value;
        if (!Header::number(p, value) || value != double(int(value))) { error(-224); return true; }
        if (const int e = backend_.voltageWarning(warn == 2, int(value))) error(int16_t(e));
        return true;
    }
    if (charge) {
        double value;
        if (!Header::number(p, value) || value != double(int(value))) { error(-224); return true; }
        if (const int e = backend_.batteryChargeOffset(int(value))) error(int16_t(e));
        return true;
    }
    char name[16];
    if (!key(p, name, sizeof name) || *p) { error(-224); return true; }
    unsigned i = 0;
    while (i < ch->count && std::strcmp(name, ch->names[i])) ++i;
    if (i == ch->count) { error(-224); return true; }
    if (ch->value() != i) {
        ch->value() = uint8_t(i);
        if (ch->value == falcon::profile && i == 1) backend_.falconLite();
        backend_.falconSettingsChanged();
    }
    return true;
}
} // namespace openosc::scpi
