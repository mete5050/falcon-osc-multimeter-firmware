#pragma once
#include "openosc/measurement/dmm/result.hpp"
#include <cstddef>
#include <cstdint>

// Falcon fork: the DMM's limit (pass/fail) window and the team's presets (iş listesi §5.1, §5.2).
// One instance (meterLimit()): the DMM panel's LIMIT row, the DMM screen's verdict and SCPI DMM:LIM:*
// share it. Not saved: a limit is a test step's, it starts off at every power-up.
namespace openosc::falcon {
enum class Verdict : uint8_t { None, Pass, Fail };
const char *verdictName(Verdict verdict); // "NONE", "PASS", "FAIL"

struct LimitPreset {
    char name[20]{};                       // Compact (12 x 32 B): it lives in ITCM, which is all but full.
    Quantity quantity = Quantity::Unknown; // Unknown: any reading.
    float low = 0, high = 0;               // NaN: no bound on that side.
};

class MeterLimit {
public:
    static constexpr unsigned MaxPresets = 12;
    static constexpr const char *PresetFile = "/openosc/falcon_presets.json";
    MeterLimit();

    bool enabled() const { return enabled_; }
    void enable(bool on) { enabled_ = on; }
    double low() const { return low_; }
    double high() const { return high_; }
    Quantity quantity() const { return quantity_; }
    const char *name() const { return name_; }
    int preset() const { return preset_; } // -1: a custom window (SCPI).
    // A custom window: either bound may be NaN (none); both NaN or low > high is refused.
    bool window(double low, double high, Quantity quantity = Quantity::Unknown);
    bool lowBound(double value) { return window(value, high_, quantity_); }
    bool highBound(double value) { return window(low_, value, quantity_); }
    // -1: off; else preset `index` in force and the limit on.
    bool apply(int index);
    int find(const char *name) const; // Case-insensitive; -1 when none.

    unsigned presetCount() const { return count_; }
    const LimitPreset &presetAt(unsigned index) const { return presets_[index < count_ ? index : 0]; }
    // The verdict on a reading: None when off, without a reading or of another quantity. OL is +infinity
    // (an open circuit passes "no short", fails an igniter window).
    Verdict evaluate(const dmm::Result &result, DataStatus status) const;

    void builtin();                                // The table in falcon_limit.cpp.
    bool parse(const char *json, size_t bytes);    // falcon_presets.json; false leaves the table as it was.
    bool load();                                   // PresetFile when present and valid, else builtin().
    // Falcon §11.3 (the panel's preset editor): add or replace `name`; remove it; write PresetFile.
    bool define(const char *name, Quantity quantity, double low, double high);
    bool remove(const char *name);
    bool save() const;
    static const char *unitName(Quantity quantity); // "V", "OHM", ...; "" for any.
    static bool unitOf(const char *text, Quantity &quantity); // The file's units, "" or "ANY" for any.
    // "3.135 .. 3.465 V", "> 1 kOhm" ...
    static void describe(const LimitPreset &preset, char *output, size_t capacity);

private:
    LimitPreset presets_[MaxPresets];
    unsigned count_ = 0;
    bool enabled_ = false;
    double low_, high_;
    Quantity quantity_ = Quantity::Unknown;
    char name_[20] = "CUSTOM";
    int preset_ = -1;
};
MeterLimit &meterLimit();
} // namespace openosc::falcon
