#pragma once
#include <cstddef>
#include <cstdint>

// Falcon: UTC kept by the MCU's RTC from the 32.768 kHz crystal (LSE), so that the clock can outlive a
// power-off. Whether the board carries the crystal and feeds VBAT is only known from describe(); without
// them every call here does nothing and the time is the host's, counted until power-off. All state is in
// the backup domain's registers (no RAM). A backup domain already set up for another clock is left alone.
namespace openosc {
// Civil date and time of UTC seconds, 2000-01-01 to 2099-12-31 (the RTC's two-digit year).
struct CivilTime {
    static constexpr uint32_t First = 946684800u, Last = 4102444799u;
    unsigned year = 0, month = 0, day = 0, hour = 0, minute = 0, second = 0, weekday = 0; // year 0..99; Monday 1.
    static constexpr CivilTime from(uint32_t utc) {
        const uint32_t days = utc / 86400, rest = utc % 86400;
        const uint32_t z = days + 719468, era = z / 146097, doe = z % 146097;
        const uint32_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
        const uint32_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100), mp = (5 * doy + 2) / 153;
        CivilTime t;
        t.day = doy - (153 * mp + 2) / 5 + 1;
        t.month = mp < 10 ? mp + 3 : mp - 9;
        t.year = yoe + era * 400 + (t.month <= 2 ? 1 : 0) - 2000;
        t.hour = rest / 3600; t.minute = rest / 60 % 60; t.second = rest % 60;
        t.weekday = (days + 3) % 7 + 1;
        return t;
    }
    constexpr uint32_t utc() const {
        const uint32_t y = year + 2000 - (month <= 2 ? 1 : 0), era = y / 400, yoe = y % 400;
        const uint32_t doy = (153 * (month > 2 ? month - 3 : month + 9) + 2) / 5 + day - 1;
        return (era * 146097 + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468) * 86400 + hour * 3600 + minute * 60 + second;
    }
};
struct RtcClock {
    static void begin();              // Starts the LSE; does not wait for it.
    static uint32_t read();           // UTC seconds; 0: the RTC holds no time of ours.
    static bool write(uint32_t utc);  // False: no crystal running, or the RTC is clocked by something else.
    // "lse,<on>,<ready>,sel,<RTCSEL>,kept,<holds a time>"
    static void describe(char *text, size_t size);
};
} // namespace openosc
