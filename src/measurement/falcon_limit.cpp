#include "openosc/measurement/falcon_limit.hpp"
#include "openosc/storage/json_files.hpp"
#include "openosc/settings/json_workspace.hpp"
#include "openosc/settings/theme_json.hpp"
#include <ArduinoJson.h>
#include <cmath>
#include <new>
#include <cstdio>
#include <cstring>
#include <strings.h>

namespace openosc::falcon {
namespace {
constexpr double None = NAN;
struct Builtin { const char *name; Quantity quantity; double low, high; };
// Falcon Rocket Team's checks (iş listesi §5.2). ASCII names: the UI fonts have no Turkish letters.
constexpr Builtin Table[] = {
    {"RAY 1V8", Quantity::Voltage, 1.71, 1.89},
    {"RAY 3V3", Quantity::Voltage, 3.135, 3.465},
    {"RAY 5V", Quantity::Voltage, 4.75, 5.25},
    {"RAY 12V", Quantity::Voltage, 11.4, 12.6},
    {"LIPO 1S UCUS", Quantity::Voltage, 4.00, 4.22},
    {"LIPO 2S UCUS", Quantity::Voltage, 8.00, 8.44},
    {"LIPO 3S UCUS", Quantity::Voltage, 12.00, 12.66},
    {"LIPO 4S UCUS", Quantity::Voltage, 16.00, 16.88},
    {"ATESLEYICI", Quantity::Resistance, 0.8, 2.5},
    {"KISA DEVRE YOK", Quantity::Resistance, 1000, None},
    {"LOAD CELL 350", Quantity::Resistance, 340, 420},
};
struct UnitName { const char *text; Quantity quantity; };
constexpr UnitName Units[] = {{"V", Quantity::Voltage}, {"A", Quantity::Current}, {"OHM", Quantity::Resistance},
                              {"F", Quantity::Capacitance}, {"HZ", Quantity::Frequency}, {"C", Quantity::Temperature}};
const char *unitText(Quantity q) {
    for (const auto &u : Units) if (u.quantity == q) return q == Quantity::Resistance ? "Ohm" : u.text;
    return "";
}
template <size_t N> void copyName(char (&output)[N], const char *name) {
    std::snprintf(output, sizeof output, "%s", name ? name : "");
}
// "3.135", "1k", "2.5": short engineering text for the window.
void engineering(double value, char *output, size_t capacity) {
    const double magnitude = std::fabs(value);
    if (magnitude >= 1e6) std::snprintf(output, capacity, "%gM", value / 1e6);
    else if (magnitude >= 1e3) std::snprintf(output, capacity, "%gk", value / 1e3);
    else if (magnitude > 0 && magnitude < 1e-3) std::snprintf(output, capacity, "%gu", value * 1e6);
    else if (magnitude > 0 && magnitude < 1) std::snprintf(output, capacity, "%gm", value * 1e3);
    else std::snprintf(output, capacity, "%g", value);
}
}

const char *verdictName(Verdict verdict) {
    return verdict == Verdict::Pass ? "PASS" : verdict == Verdict::Fail ? "FAIL" : "NONE";
}

MeterLimit::MeterLimit() : low_(NAN), high_(NAN) { builtin(); }

bool MeterLimit::window(double low, double high, Quantity quantity) {
    if (std::isnan(low) && std::isnan(high)) return false;
    if (!std::isnan(low) && !std::isnan(high) && low > high) return false;
    low_ = low; high_ = high; quantity_ = quantity; preset_ = -1;
    copyName(name_, "CUSTOM");
    return true;
}

bool MeterLimit::apply(int index) {
    if (index < 0) { enabled_ = false; return true; }
    if (unsigned(index) >= count_) return false;
    const auto &p = presets_[index];
    low_ = p.low; high_ = p.high; quantity_ = p.quantity; preset_ = index;
    copyName(name_, p.name);
    enabled_ = true;
    return true;
}

int MeterLimit::find(const char *name) const {
    for (unsigned i = 0; i < count_; ++i) if (!strcasecmp(presets_[i].name, name)) return int(i);
    return -1;
}

Verdict MeterLimit::evaluate(const dmm::Result &result, DataStatus status) const {
    if (!enabled_) return Verdict::None;
    const auto &primary = result.primary;
    double value;
    if (primary.status == DataStatus::Overload || status == DataStatus::Overload) value = INFINITY;
    else if (status != DataStatus::Ok || !primary.valid()) return Verdict::None;
    else value = primary.si;
    if (quantity_ != Quantity::Unknown && primary.quantity != quantity_) return Verdict::None;
    if (!std::isnan(low_) && value < low_) return Verdict::Fail;
    if (!std::isnan(high_) && value > high_) return Verdict::Fail;
    return Verdict::Pass;
}

void MeterLimit::builtin() {
    count_ = 0;
    for (const auto &b : Table) {
        auto &p = presets_[count_++];
        copyName(p.name, b.name); p.quantity = b.quantity; p.low = float(b.low); p.high = float(b.high);
    }
}

bool MeterLimit::parse(const char *json, size_t bytes) {
    // The shared JSON workspace (as the theme and settings files): no buffer of its own in RAM.
    JsonWorkspace::Document<ThemeDocumentCapacity> lease;
    if (!lease) return false;
    auto &document = *lease;
    if (deserializeJson(document, json, bytes)) return false;
    const auto list = document["presets"].as<JsonArrayConst>();
    if (list.isNull() || !list.size()) return false;
    LimitPreset parsed[MaxPresets];
    unsigned n = 0;
    for (JsonObjectConst item : list) {
        if (n == MaxPresets) break;
        const char *name = item["name"] | "";
        if (!*name) return false;
        auto &p = parsed[n];
        copyName(p.name, name);
        p.quantity = Quantity::Unknown;
        if (const char *unit = item["quantity"]) {
            bool known = false;
            for (const auto &u : Units) if (!strcasecmp(u.text, unit)) { p.quantity = u.quantity; known = true; }
            if (!known) return false;
        }
        p.low = item["low"].is<double>() ? float(item["low"].as<double>()) : NAN;
        p.high = item["high"].is<double>() ? float(item["high"].as<double>()) : NAN;
        if (std::isnan(p.low) && std::isnan(p.high)) return false;
        if (!std::isnan(p.low) && !std::isnan(p.high) && p.low > p.high) return false;
        ++n;
    }
    for (unsigned i = 0; i < n; ++i) presets_[i] = parsed[i];
    count_ = n;
    return true;
}

bool MeterLimit::load() {
    {
        JsonWorkspace::Text text;
        size_t bytes = 0;
        if (text && JsonFiles::read(PresetFile, text.data(), text.capacity(), bytes) == JsonFiles::ReadResult::Complete &&
            parse(text.data(), bytes)) return true;
    }
    builtin();
    return false;
}

void MeterLimit::describe(const LimitPreset &p, char *output, size_t capacity) {
    char low[16], high[16];
    const char *unit = unitText(p.quantity);
    if (!std::isnan(p.low) && !std::isnan(p.high)) {
        engineering(p.low, low, sizeof low); engineering(p.high, high, sizeof high);
        std::snprintf(output, capacity, "%s..%s %s", low, high, unit);
    } else if (!std::isnan(p.low)) {
        engineering(p.low, low, sizeof low);
        std::snprintf(output, capacity, ">%s %s", low, unit);
    } else {
        engineering(p.high, high, sizeof high);
        std::snprintf(output, capacity, "<%s %s", high, unit);
    }
}

const char *MeterLimit::unitName(Quantity q) {
    for (const auto &u : Units) if (u.quantity == q) return u.text;
    return "";
}
bool MeterLimit::unitOf(const char *text, Quantity &quantity) {
    if (!*text || !strcasecmp(text, "ANY")) { quantity = Quantity::Unknown; return true; }
    for (const auto &u : Units) if (!strcasecmp(u.text, text)) { quantity = u.quantity; return true; }
    return false;
}
bool MeterLimit::define(const char *name, Quantity quantity, double low, double high) {
    if (!name || !*name || std::strlen(name) >= sizeof presets_[0].name) return false;
    if (std::isnan(low) && std::isnan(high)) return false;
    if (!std::isnan(low) && !std::isnan(high) && low > high) return false;
    int index = find(name);
    if (index < 0) {
        if (count_ == MaxPresets) return false;
        index = int(count_++);
    }
    auto &p = presets_[index];
    copyName(p.name, name); p.quantity = quantity; p.low = float(low); p.high = float(high);
    if (preset_ == index) apply(index); // The window in force follows its preset.
    return true;
}
bool MeterLimit::remove(const char *name) {
    const int index = find(name);
    if (index < 0 || count_ == 1) return false; // The table never goes empty (the file would not load).
    for (unsigned i = unsigned(index); i + 1 < count_; ++i) presets_[i] = presets_[i + 1];
    --count_;
    if (preset_ == index) { enabled_ = false; preset_ = -1; }
    else if (preset_ > index) --preset_;
    return true;
}
bool MeterLimit::save() const {
    JsonWorkspace::Text text;
    if (!text) return false;
    char *out = text.data();
    const size_t capacity = text.capacity();
    size_t used = size_t(std::snprintf(out, capacity, "{\"presets\":["));
    for (unsigned i = 0; i < count_ && used < capacity; ++i) {
        const auto &p = presets_[i];
        used += size_t(std::snprintf(out + used, capacity - used, "%s{\"name\":\"%s\"", i ? "," : "", p.name));
        if (p.quantity != Quantity::Unknown && used < capacity) used += size_t(std::snprintf(out + used, capacity - used, ",\"quantity\":\"%s\"", unitName(p.quantity)));
        if (!std::isnan(p.low) && used < capacity) used += size_t(std::snprintf(out + used, capacity - used, ",\"low\":%.7g", double(p.low)));
        if (!std::isnan(p.high) && used < capacity) used += size_t(std::snprintf(out + used, capacity - used, ",\"high\":%.7g", double(p.high)));
        if (used < capacity) used += size_t(std::snprintf(out + used, capacity - used, "}"));
    }
    if (used < capacity) used += size_t(std::snprintf(out + used, capacity - used, "]}\n"));
    return used < capacity && JsonFiles::write(PresetFile, out, used);
}

MeterLimit &meterLimit() {
    // ITCM (.dmm_log, zeroed at reset), not DTCM: the application stack shares DTCM (a 1 KiB smaller stack overflowed on the scope screen).
    __attribute__((section(".dmm_log"))) static MeterLimit limit;
    return limit;
}
} // namespace openosc::falcon
